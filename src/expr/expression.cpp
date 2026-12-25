#include <dataflow/expr/expression.hpp>

#include <string>

namespace dataflow::expr
{

std::string_view symbol(UnaryOp op) noexcept
{
    switch (op)
    {
    case UnaryOp::Not:
        return "!";
    case UnaryOp::Negate:
        return "-";
    }
    return "?";
}

std::string_view symbol(BinaryOp op) noexcept
{
    switch (op)
    {
    case BinaryOp::Or:
        return "||";
    case BinaryOp::And:
        return "&&";
    case BinaryOp::Equal:
        return "==";
    case BinaryOp::NotEqual:
        return "!=";
    case BinaryOp::Less:
        return "<";
    case BinaryOp::LessEqual:
        return "<=";
    case BinaryOp::Greater:
        return ">";
    case BinaryOp::GreaterEqual:
        return ">=";
    case BinaryOp::Contains:
        return "contains";
    case BinaryOp::StartsWith:
        return "starts_with";
    case BinaryOp::Add:
        return "+";
    case BinaryOp::Subtract:
        return "-";
    case BinaryOp::Multiply:
        return "*";
    case BinaryOp::Divide:
        return "/";
    }
    return "?";
}

namespace
{

[[nodiscard]] bool is_bare_name(const std::string& name)
{
    // The same rule as the lexer, so that the printed name lexes back to the same field.
    if (name.empty() || name == "true" || name == "false" || name == "null" || name == "contains" ||
        name == "starts_with")
    {
        return false;
    }
    const auto start = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    if (!start(name.front()) || name.back() == '.' || name.find("..") != std::string::npos)
    {
        return false;
    }
    for (const char c : name)
    {
        if (!start(c) && !(c >= '0' && c <= '9') && c != '.')
        {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::string quote_string(const std::string& text)
{
    std::string out = "'";
    for (const char c : text)
    {
        switch (c)
        {
        case '\\':
            out += "\\\\";
            break;
        case '\'':
            out += "\\'";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            out += c;
        }
    }
    return out + "'";
}

[[nodiscard]] std::string field_name(const std::string& name)
{
    if (is_bare_name(name))
    {
        return name;
    }
    std::string out = "`";
    for (const char c : name)
    {
        out += c;
        if (c == '`')
        {
            out += '`';
        }
    }
    return out + "`";
}

[[nodiscard]] std::string literal(const Value& value)
{
    switch (value.type())
    {
    case ValueType::Null:
        return "null";
    case ValueType::String:
        return quote_string(std::get<std::string>(value.storage()));
    case ValueType::Bool:
    case ValueType::Int:
    case ValueType::Double:
        return to_text(value);
    }
    return "?";
}

} // namespace

std::string to_string(const Expression& expression)
{
    struct Visitor
    {
        std::string operator()(const Literal& node) const { return literal(node.value); }
        std::string operator()(const Field& node) const { return field_name(node.name); }
        std::string operator()(const Unary& node) const
        {
            return "(" + std::string(symbol(node.op)) + to_string(*node.operand) + ")";
        }
        std::string operator()(const Binary& node) const
        {
            return "(" + to_string(*node.left) + " " + std::string(symbol(node.op)) + " " + to_string(*node.right) +
                   ")";
        }
    };
    return std::visit(Visitor{}, expression.node);
}

} // namespace dataflow::expr
