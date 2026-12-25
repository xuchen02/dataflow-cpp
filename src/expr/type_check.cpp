#include "node.hpp"

#include <dataflow/expr/parser.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace dataflow::expr
{

namespace
{

constexpr ValueType all_types[] = {ValueType::Null, ValueType::Bool, ValueType::Int, ValueType::Double,
                                   ValueType::String};

constexpr bool is_number(ValueType type) noexcept
{
    return type == ValueType::Int || type == ValueType::Double;
}

/// For error messages: the types an operand may have besides null.
std::string describe_operand(TypeSet types)
{
    const TypeSet values = types.without(ValueType::Null);
    if (values == TypeSet::any().without(ValueType::Null))
    {
        return "any type";
    }
    return to_string(values.empty() ? types : values);
}

/// The number of single-byte edits that turn `a` into `b` (Levenshtein distance).
std::size_t edit_distance(std::string_view a, std::string_view b)
{
    std::vector<std::size_t> previous(b.size() + 1);
    std::vector<std::size_t> current(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j)
    {
        previous[j] = j;
    }
    for (std::size_t i = 1; i <= a.size(); ++i)
    {
        current[0] = i;
        for (std::size_t j = 1; j <= b.size(); ++j)
        {
            const std::size_t substitution = previous[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1);
            current[j] = std::min({previous[j] + 1, current[j - 1] + 1, substitution});
        }
        std::swap(previous, current);
    }
    return previous[b.size()];
}

/// The column name closest to `name`, if one is close enough to be a likely typo.
std::optional<std::string> suggest(std::string_view name, const Schema& schema)
{
    std::optional<std::string> best;
    std::size_t best_distance = 0;
    for (const Column& column : schema.columns())
    {
        const std::size_t distance = edit_distance(name, column.name);
        const std::size_t allowed = std::max<std::size_t>(2, std::max(name.size(), column.name.size()) / 3);
        if (distance <= allowed && distance < name.size() && (!best || distance < best_distance))
        {
            best = column.name;
            best_distance = distance;
        }
    }
    return best;
}

using Node = CompiledExpression::Node;

/// Turns the syntax tree into compiled nodes, resolving field names and checking types.
class Compiler
{
public:
    explicit Compiler(const Schema& schema) noexcept : schema_(schema) {}

    /// Adds `expression` and its children; returns the index of its node.
    Result<std::size_t> add(const Expression& expression)
    {
        return std::visit([&](const auto& node) { return add(node, expression.span); }, expression.node);
    }

    std::vector<Node> nodes;
    std::size_t fields_needed = 0;

private:
    Result<std::size_t> add(const Literal& literal, Span span)
    {
        Node node;
        node.kind = Node::Kind::Literal;
        node.literal = literal.value;
        node.type = TypeSet::of(literal.value.type());
        return push(std::move(node), span);
    }

    Result<std::size_t> add(const Field& field, Span span)
    {
        const auto index = schema_.find(field.name);
        if (!index)
        {
            std::string message = "unknown field '" + field.name + "'";
            if (const auto suggestion = suggest(field.name, schema_))
            {
                message += " (did you mean '" + *suggestion + "'?)";
            }
            return error_at(span, std::move(message));
        }
        const Column& column = schema_.column(*index);
        Node node;
        node.kind = Node::Kind::Field;
        node.field = *index;
        // A forced type still allows null: an empty field is null whatever the type.
        node.type = column.type ? TypeSet::of(*column.type) | TypeSet::of(ValueType::Null) : TypeSet::any();
        fields_needed = std::max(fields_needed, *index + 1);
        return push(std::move(node), span);
    }

    Result<std::size_t> add(const Unary& unary, Span span)
    {
        const auto operand = add(*unary.operand);
        if (!operand)
        {
            return operand;
        }
        const TypeSet operand_types = nodes[operand.value()].type;
        TypeSet all;
        TypeSet from_values; // ignoring null, which every operator accepts
        for (const ValueType type : all_types)
        {
            if (operand_types.contains(type))
            {
                const TypeSet result = result_types(unary.op, type);
                all |= result;
                if (type != ValueType::Null)
                {
                    from_values |= result;
                }
            }
        }
        if (all.empty() || (!operand_types.without(ValueType::Null).empty() && from_values.empty()))
        {
            return error_at(span, "cannot apply '" + std::string(symbol(unary.op)) + "' to " +
                                      describe_operand(operand_types));
        }
        Node node;
        node.kind = Node::Kind::Unary;
        node.unary_op = unary.op;
        node.left = operand.value();
        node.type = all;
        return push(std::move(node), span);
    }

    Result<std::size_t> add(const Binary& binary, Span span)
    {
        const auto left = add(*binary.left);
        if (!left)
        {
            return left;
        }
        const auto right = add(*binary.right);
        if (!right)
        {
            return right;
        }
        const TypeSet left_types = nodes[left.value()].type;
        const TypeSet right_types = nodes[right.value()].type;
        TypeSet all;
        TypeSet from_values;
        for (const ValueType l : all_types)
        {
            for (const ValueType r : all_types)
            {
                if (left_types.contains(l) && right_types.contains(r))
                {
                    const TypeSet result = result_types(binary.op, l, r);
                    all |= result;
                    if (l != ValueType::Null && r != ValueType::Null)
                    {
                        from_values |= result;
                    }
                }
            }
        }
        // Null alone must not hide a mismatch: with `name` forced to string, `name + 1` is only
        // valid when name is null, which is surely a mistake.
        const bool both_have_values =
            !left_types.without(ValueType::Null).empty() && !right_types.without(ValueType::Null).empty();
        if (all.empty() || (both_have_values && from_values.empty()))
        {
            return error_at(binary.op_span, "cannot apply '" + std::string(symbol(binary.op)) + "' to " +
                                                describe_operand(left_types) + " and " +
                                                describe_operand(right_types));
        }
        Node node;
        node.kind = Node::Kind::Binary;
        node.binary_op = binary.op;
        node.left = left.value();
        node.right = right.value();
        node.type = all;
        return push(std::move(node), span);
    }

    Result<std::size_t> push(Node node, Span span)
    {
        node.span = span;
        nodes.push_back(std::move(node));
        return nodes.size() - 1;
    }

    static Error error_at(Span span, std::string message)
    {
        return Error{.message = std::move(message), .line = 0, .column = span.offset + 1};
    }

    const Schema& schema_;
};

} // namespace

TypeSet result_types(UnaryOp op, ValueType operand) noexcept
{
    if (operand == ValueType::Null)
    {
        return TypeSet::of(ValueType::Null);
    }
    switch (op)
    {
    case UnaryOp::Not:
        return operand == ValueType::Bool ? TypeSet::of(ValueType::Bool) : TypeSet{};
    case UnaryOp::Negate:
        return is_number(operand) ? TypeSet::of(operand) : TypeSet{};
    }
    return {};
}

TypeSet result_types(BinaryOp op, ValueType left, ValueType right) noexcept
{
    using enum ValueType;
    const bool any_null = left == Null || right == Null;
    // Each operand must be one of the accepted types or null; then null gives null.
    const auto accepts = [&](auto accepted) { return (left == Null || accepted(left)) && (right == Null || accepted(right)); };
    switch (op)
    {
    case BinaryOp::Or:
    case BinaryOp::And:
        if (!accepts([](ValueType t) { return t == Bool; }))
        {
            return {};
        }
        if (left == Null && right == Null)
        {
            return TypeSet::of(Null);
        }
        // false && null is false, but true && null is null (three-valued logic).
        return any_null ? TypeSet::of(Bool) | TypeSet::of(Null) : TypeSet::of(Bool);
    case BinaryOp::Equal:
    case BinaryOp::NotEqual:
        if (any_null || (is_number(left) && is_number(right)) || left == right)
        {
            return TypeSet::of(Bool);
        }
        return {};
    case BinaryOp::Less:
    case BinaryOp::LessEqual:
    case BinaryOp::Greater:
    case BinaryOp::GreaterEqual:
        if (any_null)
        {
            return accepts([](ValueType t) { return is_number(t) || t == String; }) ? TypeSet::of(Null) : TypeSet{};
        }
        if ((is_number(left) && is_number(right)) || (left == String && right == String))
        {
            return TypeSet::of(Bool);
        }
        return {};
    case BinaryOp::Contains:
    case BinaryOp::StartsWith:
        if (!accepts([](ValueType t) { return t == String; }))
        {
            return {};
        }
        return TypeSet::of(any_null ? Null : Bool);
    case BinaryOp::Add:
    case BinaryOp::Subtract:
    case BinaryOp::Multiply:
        if (!accepts(is_number))
        {
            return {};
        }
        if (any_null)
        {
            return TypeSet::of(Null);
        }
        return TypeSet::of(left == Int && right == Int ? Int : Double);
    case BinaryOp::Divide:
        if (!accepts(is_number))
        {
            return {};
        }
        return TypeSet::of(any_null ? Null : Double);
    }
    return {};
}

CompiledExpression::CompiledExpression(std::string source, std::vector<Node> nodes, std::size_t fields_needed)
    : source_(std::move(source)), nodes_(std::move(nodes)), fields_needed_(fields_needed)
{
}

CompiledExpression::CompiledExpression(CompiledExpression&&) noexcept = default;
CompiledExpression& CompiledExpression::operator=(CompiledExpression&&) noexcept = default;
CompiledExpression::~CompiledExpression() = default;

TypeSet CompiledExpression::type() const noexcept
{
    return nodes_.back().type;
}

Result<CompiledExpression> CompiledExpression::compile(std::string_view text, const Schema& schema)
{
    const auto parsed = parse_expression(text);
    if (!parsed)
    {
        return parsed.error();
    }
    Compiler compiler(schema);
    if (const auto root = compiler.add(parsed.value()); !root)
    {
        return root.error();
    }
    return CompiledExpression(std::string(text), std::move(compiler.nodes), compiler.fields_needed);
}

Result<CompiledExpression> CompiledExpression::compile_condition(std::string_view text, const Schema& schema)
{
    auto compiled = compile(text, schema);
    if (compiled && !compiled.value().type().contains(ValueType::Bool))
    {
        const Node& root = compiled.value().nodes_.back();
        return Error{.message = "a condition must give true or false, but this expression gives " +
                                to_string(root.type),
                     .line = 0,
                     .column = root.span.offset + 1};
    }
    return compiled;
}

} // namespace dataflow::expr
