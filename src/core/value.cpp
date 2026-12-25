#include <dataflow/core/value.hpp>

#include <array>
#include <charconv>
#include <cmath>
#include <stdexcept>
#include <system_error>
#include <type_traits>

namespace dataflow
{

// ValueType mirrors the order of the Storage alternatives: Value::type() relies on it.
static_assert(std::is_same_v<std::variant_alternative_t<0, Value::Storage>, std::monostate>);
static_assert(std::is_same_v<std::variant_alternative_t<1, Value::Storage>, bool>);
static_assert(std::is_same_v<std::variant_alternative_t<2, Value::Storage>, std::int64_t>);
static_assert(std::is_same_v<std::variant_alternative_t<3, Value::Storage>, double>);
static_assert(std::is_same_v<std::variant_alternative_t<4, Value::Storage>, std::string>);
static_assert(static_cast<std::size_t>(ValueType::String) == std::variant_size_v<Value::Storage> - 1);

std::string_view to_string(ValueType type) noexcept
{
    switch (type)
    {
    case ValueType::Null:
        return "null";
    case ValueType::Bool:
        return "bool";
    case ValueType::Int:
        return "int";
    case ValueType::Double:
        return "double";
    case ValueType::String:
        return "string";
    }
    return "unknown";
}

namespace
{

std::string double_to_text(double value)
{
    if (std::isnan(value))
    {
        return "nan";
    }
    if (std::isinf(value))
    {
        return value > 0 ? "inf" : "-inf";
    }

    // The shortest text that reads back to exactly the same double; 32 characters is more than
    // the longest such form ("-2.2250738585072014e-308" is 24).
    std::array<char, 32> buffer{};
    const auto [end, error] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    if (error != std::errc{})
    {
        throw std::logic_error("std::to_chars needs more than 32 characters for a double");
    }
    std::string text(buffer.data(), end);

    // "3" would infer back as an int: keep the value a double.
    if (text.find_first_of(".e") == std::string::npos)
    {
        text += ".0";
    }
    return text;
}

} // namespace

std::string to_text(const Value& value)
{
    struct Visitor
    {
        std::string operator()(std::monostate) const { return {}; }
        std::string operator()(bool b) const { return b ? "true" : "false"; }
        std::string operator()(std::int64_t i) const { return std::to_string(i); }
        std::string operator()(double d) const { return double_to_text(d); }
        std::string operator()(const std::string& s) const { return s; }
    };
    return std::visit(Visitor{}, value.storage());
}

} // namespace dataflow
