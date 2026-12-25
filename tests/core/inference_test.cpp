#include <dataflow/core/inference.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <ostream>
#include <string>
#include <string_view>

namespace dataflow
{

// Readable failure messages: "int 42" instead of a dump of bytes.
void PrintTo(const Value& value, std::ostream* os)
{
    *os << to_string(value.type()) << " '" << to_text(value) << "'";
}

namespace
{

struct InferenceCase
{
    std::string_view text;
    Value expected;
};

std::ostream& operator<<(std::ostream& os, const InferenceCase& c)
{
    return os << "'" << c.text << "'";
}

class InferValue : public testing::TestWithParam<InferenceCase>
{
};

TEST_P(InferValue, FollowsTheDataModelRules)
{
    EXPECT_EQ(infer_value(GetParam().text), GetParam().expected);
}

Value str(std::string_view s)
{
    return Value::string(std::string(s));
}

// One row per line of the inference table in docs/DATA_MODEL.md, plus the edges around each.
INSTANTIATE_TEST_SUITE_P(
    DataModelTable, InferValue,
    testing::Values(
        // Missing value
        InferenceCase{"", Value::null()},
        // Booleans, any letter case, whole word only
        InferenceCase{"true", Value::boolean(true)}, InferenceCase{"FALSE", Value::boolean(false)},
        InferenceCase{"True", Value::boolean(true)}, InferenceCase{"truee", str("truee")},
        InferenceCase{"yes", str("yes")},
        // Integers
        InferenceCase{"42", Value::integer(42)}, InferenceCase{"-7", Value::integer(-7)},
        InferenceCase{"+3", Value::integer(3)}, InferenceCase{"0", Value::integer(0)},
        InferenceCase{"-0", Value::integer(0)}, InferenceCase{"1", Value::integer(1)},
        InferenceCase{"9223372036854775807", Value::integer(std::numeric_limits<std::int64_t>::max())},
        InferenceCase{"-9223372036854775808", Value::integer(std::numeric_limits<std::int64_t>::min())},
        // Leading zeros mark codes, not numbers
        InferenceCase{"007", str("007")}, InferenceCase{"-01", str("-01")}, InferenceCase{"00", str("00")},
        InferenceCase{"00.5", str("00.5")},
        // Beyond 64 bits: still a number, as a double
        InferenceCase{"9223372036854775808", Value::floating(9223372036854775808.0)},
        InferenceCase{"-9223372036854775809", Value::floating(-9223372036854775809.0)},
        // Doubles
        InferenceCase{"3.5", Value::floating(3.5)}, InferenceCase{"-0.25", Value::floating(-0.25)},
        InferenceCase{".5", Value::floating(0.5)}, InferenceCase{"5.", Value::floating(5.0)},
        InferenceCase{"1e-3", Value::floating(1e-3)}, InferenceCase{"2E+10", Value::floating(2e10)},
        InferenceCase{"+1.5", Value::floating(1.5)}, InferenceCase{"0.5", Value::floating(0.5)},
        InferenceCase{"1e5", Value::floating(1e5)},
        // Beyond double
        InferenceCase{"1e999", str("1e999")}, InferenceCase{"-1e999", str("-1e999")},
        // Not plain decimal numbers
        InferenceCase{"inf", str("inf")}, InferenceCase{"-inf", str("-inf")}, InferenceCase{"nan", str("nan")},
        InferenceCase{"infinity", str("infinity")}, InferenceCase{"0x1F", str("0x1F")},
        InferenceCase{"1_000", str("1_000")}, InferenceCase{"1,5", str("1,5")}, InferenceCase{"1e", str("1e")},
        InferenceCase{".", str(".")}, InferenceCase{"-", str("-")}, InferenceCase{"+", str("+")},
        InferenceCase{"+-1", str("+-1")}, InferenceCase{"--1", str("--1")}, InferenceCase{"1.2.3", str("1.2.3")},
        InferenceCase{"12a", str("12a")},
        // Spaces are data: nothing is trimmed
        InferenceCase{" 42", str(" 42")}, InferenceCase{"42 ", str("42 ")}, InferenceCase{" true", str(" true")},
        InferenceCase{" ", str(" ")},
        // Only an empty field is missing
        InferenceCase{"null", str("null")}, InferenceCase{"NULL", str("NULL")}, InferenceCase{"N/A", str("N/A")},
        // Everything else
        InferenceCase{"GET /api/orders", str("GET /api/orders")}, InferenceCase{"señal", str("señal")}));

TEST(ConvertValue, EmptyTextIsNullForEveryType)
{
    for (const auto type : {ValueType::Null, ValueType::Bool, ValueType::Int, ValueType::Double, ValueType::String})
    {
        const auto result = convert_value("", type);
        ASSERT_TRUE(result.has_value()) << to_string(type);
        EXPECT_TRUE(result.value().is_null()) << to_string(type);
    }
}

TEST(ConvertValue, IntAcceptsLeadingZeros)
{
    EXPECT_EQ(convert_value("007", ValueType::Int).value(), Value::integer(7));
    EXPECT_EQ(convert_value("+12", ValueType::Int).value(), Value::integer(12));
}

TEST(ConvertValue, IntRejectsDecimalsWordsAndOverflowWithAReason)
{
    EXPECT_EQ(convert_value("1.5", ValueType::Int).error().message,
              "cannot convert '1.5' to int: expected a whole number");
    EXPECT_EQ(convert_value("abc", ValueType::Int).error().message,
              "cannot convert 'abc' to int: expected a whole number");
    EXPECT_EQ(convert_value("9223372036854775808", ValueType::Int).error().message,
              "cannot convert '9223372036854775808' to int: out of range for a 64-bit integer");
    EXPECT_FALSE(convert_value(" 1", ValueType::Int).has_value());
}

TEST(ConvertValue, DoubleAcceptsIntegersAndLeadingZeros)
{
    EXPECT_EQ(convert_value("42", ValueType::Double).value(), Value::floating(42.0));
    EXPECT_EQ(convert_value("007.5", ValueType::Double).value(), Value::floating(7.5));
}

TEST(ConvertValue, DoubleRejectsNonFiniteWordsAndOverflow)
{
    EXPECT_EQ(convert_value("1e999", ValueType::Double).error().message,
              "cannot convert '1e999' to double: out of range for a double");
    EXPECT_EQ(convert_value("nan", ValueType::Double).error().message,
              "cannot convert 'nan' to double: expected a decimal number");
    EXPECT_FALSE(convert_value("inf", ValueType::Double).has_value());
    EXPECT_FALSE(convert_value("1,5", ValueType::Double).has_value());
}

TEST(ConvertValue, BoolAcceptsOnlyTrueAndFalse)
{
    EXPECT_EQ(convert_value("TRUE", ValueType::Bool).value(), Value::boolean(true));
    EXPECT_EQ(convert_value("false", ValueType::Bool).value(), Value::boolean(false));
    for (const std::string_view text : {"1", "0", "yes", "t"})
    {
        EXPECT_EQ(convert_value(text, ValueType::Bool).error().message,
                  "cannot convert '" + std::string(text) + "' to bool: expected true or false");
    }
}

TEST(ConvertValue, StringKeepsTextUnchanged)
{
    EXPECT_EQ(convert_value("007", ValueType::String).value(), Value::string("007"));
    EXPECT_EQ(convert_value(" 42 ", ValueType::String).value(), Value::string(" 42 "));
}

TEST(ConvertValue, NullAcceptsOnlyEmptyText)
{
    EXPECT_EQ(convert_value("x", ValueType::Null).error().message,
              "cannot convert 'x' to null: only an empty field is null");
}

TEST(ParseField, InfersWhenTheColumnHasNoForcedType)
{
    const Column column{.name = "zip", .type = std::nullopt};
    EXPECT_EQ(parse_field(column, "007").value(), Value::string("007"));
}

TEST(ParseField, ConvertsWhenTheColumnHasAForcedType)
{
    const Column column{.name = "zip", .type = ValueType::Int};
    EXPECT_EQ(parse_field(column, "007").value(), Value::integer(7));
    EXPECT_FALSE(parse_field(column, "x7").has_value());
}

} // namespace
} // namespace dataflow
