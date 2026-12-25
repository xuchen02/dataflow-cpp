#include <dataflow/core/inference.hpp>

#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

namespace dataflow
{

namespace
{

enum class LeadingZeros : std::uint8_t
{
    Allowed,  // forced types: "007" is 7
    Rejected, // inference: "007" stays a string
};

[[nodiscard]] bool is_digit(char c) noexcept
{
    return c >= '0' && c <= '9';
}

[[nodiscard]] char to_lower_ascii(char c) noexcept
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

[[nodiscard]] bool equals_ignoring_case(std::string_view text, std::string_view lower_word) noexcept
{
    if (text.size() != lower_word.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (to_lower_ascii(text[i]) != lower_word[i])
        {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::optional<bool> parse_bool(std::string_view text) noexcept
{
    if (equals_ignoring_case(text, "true"))
    {
        return true;
    }
    if (equals_ignoring_case(text, "false"))
    {
        return false;
    }
    return std::nullopt;
}

/// Removes a leading '+', which std::from_chars does not accept. Returns nothing when the text
/// cannot be a number at all: empty, or a sign not followed by a digit or '.' ("+-1", "-", "+").
[[nodiscard]] std::optional<std::string_view> strip_plus(std::string_view text) noexcept
{
    std::string_view rest = text;
    if (!rest.empty() && (rest.front() == '+' || rest.front() == '-'))
    {
        rest.remove_prefix(1);
    }
    if (rest.empty() || !(is_digit(rest.front()) || rest.front() == '.'))
    {
        return std::nullopt;
    }
    return text.front() == '+' ? text.substr(1) : text;
}

/// "007", "-01", "00.5": a zero followed by another digit at the start of the number.
[[nodiscard]] bool has_leading_zero(std::string_view number) noexcept
{
    if (!number.empty() && number.front() == '-')
    {
        number.remove_prefix(1);
    }
    return number.size() >= 2 && number[0] == '0' && is_digit(number[1]);
}

enum class NumberStatus : std::uint8_t
{
    Ok,
    NotANumber,
    OutOfRange,
};

template <typename T>
struct Parsed
{
    NumberStatus status = NumberStatus::NotANumber;
    T value{};
};

[[nodiscard]] Parsed<std::int64_t> parse_int(std::string_view text, LeadingZeros leading_zeros) noexcept
{
    const auto number = strip_plus(text);
    if (!number || (leading_zeros == LeadingZeros::Rejected && has_leading_zero(*number)))
    {
        return {};
    }
    std::int64_t value = 0;
    const char* const end = number->data() + number->size();
    const auto [ptr, error] = std::from_chars(number->data(), end, value);
    if (ptr != end)
    {
        return {}; // stopped before the end: "12a", "1.5", "1e3"
    }
    if (error == std::errc::result_out_of_range)
    {
        return {.status = NumberStatus::OutOfRange, .value = 0};
    }
    if (error != std::errc{})
    {
        return {};
    }
    return {.status = NumberStatus::Ok, .value = value};
}

[[nodiscard]] Parsed<double> parse_double(std::string_view text, LeadingZeros leading_zeros) noexcept
{
    const auto number = strip_plus(text);
    if (!number || (leading_zeros == LeadingZeros::Rejected && has_leading_zero(*number)))
    {
        return {};
    }
    // Only plain decimal and scientific notation: std::from_chars would also accept "inf" and
    // "nan", which strip_plus already rules out because they do not start with a digit or '.'.
    // A finite text that overflows is reported as result_out_of_range, never returned as inf.
    double value = 0;
    const char* const end = number->data() + number->size();
    const auto [ptr, error] = std::from_chars(number->data(), end, value, std::chars_format::general);
    if (ptr != end)
    {
        return {};
    }
    if (error == std::errc::result_out_of_range)
    {
        return {.status = NumberStatus::OutOfRange, .value = 0};
    }
    if (error != std::errc{})
    {
        return {};
    }
    return {.status = NumberStatus::Ok, .value = value};
}

[[nodiscard]] Error conversion_error(std::string_view text, std::string_view expected, std::string_view reason = {})
{
    std::string message = "cannot convert '";
    message += text;
    message += "' to ";
    message += expected;
    if (!reason.empty())
    {
        message += ": ";
        message += reason;
    }
    return Error{.message = std::move(message), .line = 0, .column = 0};
}

} // namespace

Value infer_value(std::string_view text)
{
    if (text.empty())
    {
        return Value::null();
    }
    if (const auto b = parse_bool(text))
    {
        return Value::boolean(*b);
    }

    const auto integer = parse_int(text, LeadingZeros::Rejected);
    if (integer.status == NumberStatus::Ok)
    {
        return Value::integer(integer.value);
    }
    // An integer beyond 64 bits is still a number: it falls through to double (docs/DATA_MODEL.md).

    if (const auto floating = parse_double(text, LeadingZeros::Rejected); floating.status == NumberStatus::Ok)
    {
        return Value::floating(floating.value);
    }
    return Value::string(std::string(text));
}

Result<Value> convert_value(std::string_view text, ValueType type)
{
    if (text.empty())
    {
        return Value::null();
    }

    switch (type)
    {
    case ValueType::Null:
        return conversion_error(text, "null", "only an empty field is null");
    case ValueType::Bool:
        if (const auto b = parse_bool(text))
        {
            return Value::boolean(*b);
        }
        return conversion_error(text, "bool", "expected true or false");
    case ValueType::Int: {
        const auto integer = parse_int(text, LeadingZeros::Allowed);
        if (integer.status == NumberStatus::Ok)
        {
            return Value::integer(integer.value);
        }
        if (integer.status == NumberStatus::OutOfRange)
        {
            return conversion_error(text, "int", "out of range for a 64-bit integer");
        }
        return conversion_error(text, "int", "expected a whole number");
    }
    case ValueType::Double: {
        const auto floating = parse_double(text, LeadingZeros::Allowed);
        if (floating.status == NumberStatus::Ok)
        {
            return Value::floating(floating.value);
        }
        if (floating.status == NumberStatus::OutOfRange)
        {
            return conversion_error(text, "double", "out of range for a double");
        }
        return conversion_error(text, "double", "expected a decimal number");
    }
    case ValueType::String:
        return Value::string(std::string(text));
    }
    return conversion_error(text, "an unknown type");
}

Result<Value> parse_field(const Column& column, std::string_view text)
{
    if (column.type)
    {
        return convert_value(text, *column.type);
    }
    return infer_value(text);
}

} // namespace dataflow
