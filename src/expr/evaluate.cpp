#include "node.hpp"

#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace dataflow::expr
{

namespace
{

using Node = CompiledExpression::Node;

// The values an evaluation passes around. No operator builds a new string, so every string is a
// view of a literal or of a field: evaluating a filter allocates nothing. The alternatives are in
// ValueType order, like Value::Storage.
using Scalar = std::variant<std::monostate, bool, std::int64_t, double, std::string_view>;

ValueType type_of(const Scalar& scalar) noexcept
{
    return static_cast<ValueType>(scalar.index());
}

Scalar make_bool(bool value) noexcept
{
    return Scalar(std::in_place_type<bool>, value);
}

Scalar make_int(std::int64_t value) noexcept
{
    return Scalar(std::in_place_type<std::int64_t>, value);
}

Scalar make_double(double value) noexcept
{
    return Scalar(std::in_place_type<double>, value);
}

Scalar view(const Value& value) noexcept
{
    return std::visit(
        [](const auto& stored) -> Scalar {
            using T = std::decay_t<decltype(stored)>;
            if constexpr (std::is_same_v<T, std::string>)
            {
                return Scalar(std::in_place_type<std::string_view>, stored);
            }
            else
            {
                return Scalar(std::in_place_type<T>, stored);
            }
        },
        value.storage());
}

Value to_value(const Scalar& scalar)
{
    switch (type_of(scalar))
    {
    case ValueType::Null:
        return Value::null();
    case ValueType::Bool:
        return Value::boolean(std::get<bool>(scalar));
    case ValueType::Int:
        return Value::integer(std::get<std::int64_t>(scalar));
    case ValueType::Double:
        return Value::floating(std::get<double>(scalar));
    case ValueType::String:
        return Value::string(std::string(std::get<std::string_view>(scalar)));
    }
    return Value::null();
}

double to_double(const Scalar& number) noexcept
{
    return type_of(number) == ValueType::Int ? static_cast<double>(std::get<std::int64_t>(number))
                                             : std::get<double>(number);
}

/// Compares an integer with a double exactly. Converting the integer to double would round it
/// above 2^53, and 9007199254740993 would then equal 9007199254740992.0.
std::partial_ordering compare_exact(std::int64_t integer, double number) noexcept
{
    constexpr double two_to_63 = 9223372036854775808.0; // exactly representable
    if (number >= two_to_63)
    {
        return std::partial_ordering::less;
    }
    if (number < -two_to_63)
    {
        return std::partial_ordering::greater;
    }
    const double whole = std::trunc(number); // now within the range of int64
    const auto whole_integer = static_cast<std::int64_t>(whole);
    if (integer != whole_integer)
    {
        return integer <=> whole_integer;
    }
    return 0.0 <=> (number - whole); // the fraction, computed exactly
}

/// Orders two numbers, two strings or two booleans (the type table has ruled out other pairs).
std::partial_ordering compare(const Scalar& left, const Scalar& right) noexcept
{
    const ValueType l = type_of(left);
    const ValueType r = type_of(right);
    if (l == ValueType::String)
    {
        // Byte order: std::char_traits<char> compares as unsigned char, which for UTF-8 is code
        // point order.
        return std::get<std::string_view>(left) <=> std::get<std::string_view>(right);
    }
    if (l == ValueType::Bool)
    {
        return std::get<bool>(left) <=> std::get<bool>(right);
    }
    if (l == ValueType::Int && r == ValueType::Int)
    {
        return std::get<std::int64_t>(left) <=> std::get<std::int64_t>(right);
    }
    if (l == ValueType::Int)
    {
        return compare_exact(std::get<std::int64_t>(left), std::get<double>(right));
    }
    if (r == ValueType::Int)
    {
        return 0 <=> compare_exact(std::get<std::int64_t>(right), std::get<double>(left));
    }
    return std::get<double>(left) <=> std::get<double>(right);
}

constexpr std::int64_t int_max = std::numeric_limits<std::int64_t>::max();
constexpr std::int64_t int_min = std::numeric_limits<std::int64_t>::min();

bool add_overflows(std::int64_t a, std::int64_t b) noexcept
{
    return (b > 0 && a > int_max - b) || (b < 0 && a < int_min - b);
}

bool subtract_overflows(std::int64_t a, std::int64_t b) noexcept
{
    return (b < 0 && a > int_max + b) || (b > 0 && a < int_min + b);
}

bool multiply_overflows(std::int64_t a, std::int64_t b) noexcept
{
    if (a == 0 || b == 0)
    {
        return false;
    }
    if (a > 0)
    {
        return b > 0 ? a > int_max / b : b < int_min / a;
    }
    return b > 0 ? a < int_min / b : b < int_max / a;
}

/// Walks the compiled nodes for one record.
class Evaluator
{
public:
    Evaluator(const std::vector<Node>& nodes, std::span<const Value> fields, const std::string& source) noexcept
        : nodes_(nodes), fields_(fields), source_(source)
    {
    }

    Result<Scalar> evaluate(std::size_t index) const
    {
        const Node& node = nodes_[index];
        switch (node.kind)
        {
        case Node::Kind::Literal:
            return view(node.literal);
        case Node::Kind::Field:
            return view(fields_[node.field]);
        case Node::Kind::Unary:
            return unary(node);
        case Node::Kind::Binary:
            if (node.binary_op == BinaryOp::And || node.binary_op == BinaryOp::Or)
            {
                return logical(node);
            }
            return binary(node);
        }
        return Scalar{};
    }

private:
    Result<Scalar> unary(const Node& node) const
    {
        auto operand = evaluate(node.left);
        if (!operand)
        {
            return operand;
        }
        const Scalar& value = operand.value();
        const ValueType type = type_of(value);
        if (result_types(node.unary_op, type).empty())
        {
            return fail(node, "cannot apply '" + std::string(symbol(node.unary_op)) + "' to " +
                                  std::string(to_string(type)));
        }
        if (type == ValueType::Null)
        {
            return Scalar{};
        }
        if (node.unary_op == UnaryOp::Not)
        {
            return make_bool(!std::get<bool>(value));
        }
        if (type == ValueType::Int)
        {
            const std::int64_t integer = std::get<std::int64_t>(value);
            if (integer == int_min)
            {
                return fail(node, "integer overflow");
            }
            return make_int(-integer);
        }
        return make_double(-std::get<double>(value));
    }

    // && and || with three-valued logic and short-circuit evaluation (docs/EXPRESSIONS.md).
    Result<Scalar> logical(const Node& node) const
    {
        const bool is_and = node.binary_op == BinaryOp::And;
        auto left = evaluate(node.left);
        if (!left)
        {
            return left;
        }
        if (auto error = check_logical_operand(node, left.value()))
        {
            return *std::move(error);
        }
        const bool left_known = type_of(left.value()) == ValueType::Bool;
        // false && x is false, true || x is true: the right side cannot change the result.
        if (left_known && std::get<bool>(left.value()) != is_and)
        {
            return left;
        }
        auto right = evaluate(node.right);
        if (!right)
        {
            return right;
        }
        if (auto error = check_logical_operand(node, right.value()))
        {
            return *std::move(error);
        }
        if (left_known)
        {
            return right; // true && x and false || x are x
        }
        // The left side is null (unknown): only a right side that decides alone gives a boolean.
        if (type_of(right.value()) == ValueType::Bool && std::get<bool>(right.value()) != is_and)
        {
            return right;
        }
        return Scalar{};
    }

    std::optional<Error> check_logical_operand(const Node& node, const Scalar& operand) const
    {
        const ValueType type = type_of(operand);
        if (type == ValueType::Bool || type == ValueType::Null)
        {
            return std::nullopt;
        }
        return fail(node, "'" + std::string(symbol(node.binary_op)) + "' needs true, false or null, but got " +
                              std::string(to_string(type)));
    }

    Result<Scalar> binary(const Node& node) const
    {
        auto left_result = evaluate(node.left);
        if (!left_result)
        {
            return left_result;
        }
        auto right_result = evaluate(node.right);
        if (!right_result)
        {
            return right_result;
        }
        const Scalar& left = left_result.value();
        const Scalar& right = right_result.value();
        const ValueType l = type_of(left);
        const ValueType r = type_of(right);
        if (result_types(node.binary_op, l, r).empty())
        {
            return fail(node, "cannot apply '" + std::string(symbol(node.binary_op)) + "' to " +
                                  std::string(to_string(l)) + " and " + std::string(to_string(r)));
        }
        const bool any_null = l == ValueType::Null || r == ValueType::Null;
        switch (node.binary_op)
        {
        case BinaryOp::Equal:
        case BinaryOp::NotEqual: {
            const bool equal = any_null ? l == r : compare(left, right) == 0;
            return make_bool(equal == (node.binary_op == BinaryOp::Equal));
        }
        default:
            break;
        }
        if (any_null)
        {
            return Scalar{};
        }
        switch (node.binary_op)
        {
        case BinaryOp::Less:
            return make_bool(compare(left, right) < 0);
        case BinaryOp::LessEqual:
            return make_bool(compare(left, right) <= 0);
        case BinaryOp::Greater:
            return make_bool(compare(left, right) > 0);
        case BinaryOp::GreaterEqual:
            return make_bool(compare(left, right) >= 0);
        case BinaryOp::Contains:
            return make_bool(std::get<std::string_view>(left).find(std::get<std::string_view>(right)) !=
                             std::string_view::npos);
        case BinaryOp::StartsWith:
            return make_bool(std::get<std::string_view>(left).starts_with(std::get<std::string_view>(right)));
        default:
            return arithmetic(node, left, right);
        }
    }

    Result<Scalar> arithmetic(const Node& node, const Scalar& left, const Scalar& right) const
    {
        const BinaryOp op = node.binary_op;
        if (op == BinaryOp::Divide)
        {
            const double divisor = to_double(right);
            if (divisor == 0.0)
            {
                return fail(node, "division by zero");
            }
            return finite(node, to_double(left) / divisor);
        }
        if (type_of(left) == ValueType::Int && type_of(right) == ValueType::Int)
        {
            const std::int64_t a = std::get<std::int64_t>(left);
            const std::int64_t b = std::get<std::int64_t>(right);
            const bool overflows = op == BinaryOp::Add        ? add_overflows(a, b)
                                   : op == BinaryOp::Subtract ? subtract_overflows(a, b)
                                                              : multiply_overflows(a, b);
            if (overflows)
            {
                return fail(node, "integer overflow");
            }
            return make_int(op == BinaryOp::Add ? a + b : op == BinaryOp::Subtract ? a - b : a * b);
        }
        const double a = to_double(left);
        const double b = to_double(right);
        return finite(node, op == BinaryOp::Add ? a + b : op == BinaryOp::Subtract ? a - b : a * b);
    }

    Result<Scalar> finite(const Node& node, double result) const
    {
        if (!std::isfinite(result))
        {
            return fail(node, "result out of range");
        }
        return make_double(result);
    }

    /// The error, quoting the part of the expression that failed.
    Error fail(const Node& node, std::string what) const
    {
        return Error{.message = std::move(what) + " in '" + source_.substr(node.span.offset, node.span.length) + "'",
                     .line = 0,
                     .column = 0};
    }

    const std::vector<Node>& nodes_;
    std::span<const Value> fields_;
    const std::string& source_;
};

Error too_few_fields(std::size_t given, std::size_t needed)
{
    return Error{.message = "the expression reads field " + std::to_string(needed) + ", but the record has only " +
                            std::to_string(given),
                 .line = 0,
                 .column = 0};
}

} // namespace

Result<Value> CompiledExpression::evaluate(std::span<const Value> fields) const
{
    if (fields.size() < fields_needed_)
    {
        return too_few_fields(fields.size(), fields_needed_);
    }
    const auto result = Evaluator(nodes_, fields, source_).evaluate(nodes_.size() - 1);
    if (!result)
    {
        return result.error();
    }
    return to_value(result.value());
}

Result<bool> CompiledExpression::matches(std::span<const Value> fields) const
{
    if (fields.size() < fields_needed_)
    {
        return too_few_fields(fields.size(), fields_needed_);
    }
    const auto result = Evaluator(nodes_, fields, source_).evaluate(nodes_.size() - 1);
    if (!result)
    {
        return result.error();
    }
    const ValueType type = type_of(result.value());
    if (type == ValueType::Bool)
    {
        return std::get<bool>(result.value());
    }
    if (type == ValueType::Null)
    {
        return false;
    }
    return Error{.message = "a condition must give true or false, but gave " + std::string(to_string(type)),
                 .line = 0,
                 .column = 0};
}

} // namespace dataflow::expr
