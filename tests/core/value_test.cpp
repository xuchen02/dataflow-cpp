#include <dataflow/core/inference.hpp>
#include <dataflow/core/value.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string>

namespace dataflow
{
namespace
{

TEST(Value, DefaultIsNull)
{
    const Value value;
    EXPECT_TRUE(value.is_null());
    EXPECT_EQ(value.type(), ValueType::Null);
    EXPECT_EQ(value, Value::null());
}

TEST(Value, FactoriesStoreTheMatchingType)
{
    EXPECT_EQ(Value::boolean(true).type(), ValueType::Bool);
    EXPECT_EQ(Value::integer(1).type(), ValueType::Int);
    EXPECT_EQ(Value::floating(1.0).type(), ValueType::Double);
    EXPECT_EQ(Value::string("a").type(), ValueType::String);

    ASSERT_NE(Value::integer(42).get_if<std::int64_t>(), nullptr);
    EXPECT_EQ(*Value::integer(42).get_if<std::int64_t>(), 42);
    EXPECT_EQ(Value::integer(42).get_if<double>(), nullptr);
}

TEST(Value, EqualityIsStrictAboutTypes)
{
    EXPECT_NE(Value::integer(1), Value::floating(1.0));
    EXPECT_NE(Value::integer(1), Value::boolean(true));
    EXPECT_NE(Value::string(""), Value::null());
    EXPECT_EQ(Value::string("a"), Value::string("a"));
}

TEST(Value, TypeNames)
{
    EXPECT_EQ(to_string(ValueType::Null), "null");
    EXPECT_EQ(to_string(ValueType::Bool), "bool");
    EXPECT_EQ(to_string(ValueType::Int), "int");
    EXPECT_EQ(to_string(ValueType::Double), "double");
    EXPECT_EQ(to_string(ValueType::String), "string");
}

TEST(ToText, FormatsEachType)
{
    EXPECT_EQ(to_text(Value::null()), "");
    EXPECT_EQ(to_text(Value::boolean(false)), "false");
    EXPECT_EQ(to_text(Value::integer(-42)), "-42");
    EXPECT_EQ(to_text(Value::string("a,b")), "a,b");
}

TEST(ToText, DoublesUseTheShortestExactFormAndStayDoubles)
{
    EXPECT_EQ(to_text(Value::floating(3.0)), "3.0");
    EXPECT_EQ(to_text(Value::floating(-0.0)), "-0.0");
    EXPECT_EQ(to_text(Value::floating(0.1)), "0.1");
    EXPECT_EQ(to_text(Value::floating(2.5e-8)), "2.5e-08");
    EXPECT_EQ(to_text(Value::floating(1e20)), "1e+20");
}

TEST(ToText, NonFiniteDoublesHaveNames)
{
    EXPECT_EQ(to_text(Value::floating(std::numeric_limits<double>::quiet_NaN())), "nan");
    EXPECT_EQ(to_text(Value::floating(std::numeric_limits<double>::infinity())), "inf");
    EXPECT_EQ(to_text(Value::floating(-std::numeric_limits<double>::infinity())), "-inf");
}

// The property docs/DATA_MODEL.md promises: writing a value and reading it back gives the same
// value. (Not for strings that look like other types, nor for non-finite doubles.)
TEST(ToText, InfersBackToTheSameValue)
{
    const Value values[] = {
        Value::null(),
        Value::boolean(true),
        Value::boolean(false),
        Value::integer(0),
        Value::integer(std::numeric_limits<std::int64_t>::max()),
        Value::integer(std::numeric_limits<std::int64_t>::min()),
        Value::floating(0.0),
        Value::floating(3.0),
        Value::floating(0.1),
        Value::floating(-123.456),
        Value::floating(1e300),
        Value::floating(5e-324), // smallest positive double
        Value::floating(std::numeric_limits<double>::max()),
        Value::floating(9007199254740993.0),
        Value::string("hello"),
    };
    for (const auto& value : values)
    {
        EXPECT_EQ(infer_value(to_text(value)), value) << to_text(value);
    }
}

} // namespace
} // namespace dataflow
