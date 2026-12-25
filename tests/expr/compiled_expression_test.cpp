#include <dataflow/expr/compiled_expression.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace dataflow::expr
{
namespace
{

constexpr std::int64_t int_max = std::numeric_limits<std::int64_t>::max();
constexpr std::int64_t int_min = std::numeric_limits<std::int64_t>::min();

Value i(std::int64_t value)
{
    return Value::integer(value);
}
Value d(double value)
{
    return Value::floating(value);
}
Value s(std::string value)
{
    return Value::string(std::move(value));
}
Value b(bool value)
{
    return Value::boolean(value);
}
const Value null = Value::null();

// Columns without a forced type: anything goes until a record is evaluated.
const Schema& inferred()
{
    static const Schema schema = Schema::from_names({"a", "b", "c"});
    return schema;
}

// Some forced types, so that checking can find mistakes before reading data.
const Schema& typed()
{
    static const Schema schema(std::vector<Column>{{.name = "status", .type = std::nullopt},
                                {.name = "latency_ms", .type = std::nullopt},
                                {.name = "name", .type = ValueType::String},
                                {.name = "count", .type = ValueType::Int},
                                {.name = "price", .type = ValueType::Double},
                                {.name = "active", .type = ValueType::Bool},
                                {.name = "a", .type = std::nullopt}});
    return schema;
}

CompiledExpression compiled(std::string_view text, const Schema& schema = inferred())
{
    auto result = CompiledExpression::compile(text, schema);
    if (!result)
    {
        ADD_FAILURE() << text << "\n  column " << result.error().column << ": " << result.error().message;
        return std::move(CompiledExpression::compile("null", schema)).value();
    }
    return std::move(result).value();
}

Value eval(std::string_view text, const std::vector<Value>& fields = {null, null, null})
{
    const auto result = compiled(text).evaluate(fields);
    if (!result)
    {
        ADD_FAILURE() << text << ": " << result.error().message;
        return Value::string("<error>");
    }
    return result.value();
}

std::string eval_error(std::string_view text, const std::vector<Value>& fields = {null, null, null})
{
    const auto result = compiled(text).evaluate(fields);
    if (result)
    {
        ADD_FAILURE() << text << ": expected an error, got " << to_text(result.value());
        return {};
    }
    EXPECT_EQ(result.error().line, 0U);
    EXPECT_EQ(result.error().column, 0U);
    return result.error().message;
}

Error compile_error(std::string_view text, const Schema& schema = typed())
{
    const auto result = CompiledExpression::compile(text, schema);
    if (result)
    {
        ADD_FAILURE() << text << ": expected a compile error";
        return {};
    }
    return result.error();
}

TypeSet types(std::initializer_list<ValueType> list)
{
    TypeSet set;
    for (const ValueType type : list)
    {
        set |= TypeSet::of(type);
    }
    return set;
}

// --- Evaluation -------------------------------------------------------------------------------

TEST(Evaluate, TheRequirementsExample)
{
    const auto filter = compiled("status == 'error' && latency_ms > 200", typed());
    const auto record = [](Value status, Value latency) {
        return std::vector<Value>{std::move(status), std::move(latency), null, null, null, null, null};
    };
    EXPECT_TRUE(filter.matches(record(s("error"), i(250))).value());
    EXPECT_FALSE(filter.matches(record(s("error"), i(200))).value());
    EXPECT_FALSE(filter.matches(record(s("ok"), d(999.5))).value());
    EXPECT_FALSE(filter.matches(record(s("error"), null)).value()) << "unknown latency: dropped";
}

TEST(Evaluate, LiteralsAndFields)
{
    EXPECT_EQ(eval("'text'"), s("text"));
    EXPECT_EQ(eval("42"), i(42));
    EXPECT_EQ(eval("null"), null);
    EXPECT_EQ(eval("c", {null, null, s("a longer string that does not fit in place")}),
              s("a longer string that does not fit in place"));
    EXPECT_EQ(eval("a", {b(true), null, null}), b(true));
}

TEST(Evaluate, Arithmetic)
{
    EXPECT_EQ(eval("2 + 3"), i(5));
    EXPECT_EQ(eval("2 - 3"), i(-1));
    EXPECT_EQ(eval("2 * 3"), i(6));
    EXPECT_EQ(eval("2 + 0.5"), d(2.5));
    EXPECT_EQ(eval("2.5 - 2"), d(0.5));
    EXPECT_EQ(eval("1.5 * 2"), d(3.0));
    EXPECT_EQ(eval("7 / 2"), d(3.5)) << "/ always gives a double";
    EXPECT_EQ(eval("6 / 3"), d(2.0));
    EXPECT_EQ(eval("-a", {i(4), null, null}), i(-4));
    EXPECT_EQ(eval("-a", {d(0.5), null, null}), d(-0.5));
    EXPECT_EQ(eval("a * b + c", {i(2), d(1.5), i(1)}), d(4.0));
}

TEST(Evaluate, IntegerOverflowIsAnError)
{
    const auto two = [](Value x, Value y) { return std::vector<Value>{std::move(x), std::move(y), null}; };
    EXPECT_EQ(eval_error("a + b", two(i(int_max), i(1))), "integer overflow in 'a + b'");
    EXPECT_EQ(eval_error("a + b", two(i(int_min), i(-1))), "integer overflow in 'a + b'");
    EXPECT_EQ(eval_error("a - b", two(i(int_min), i(1))), "integer overflow in 'a - b'");
    EXPECT_EQ(eval_error("a - b", two(i(int_max), i(-1))), "integer overflow in 'a - b'");
    EXPECT_EQ(eval_error("-a", two(i(int_min), null)), "integer overflow in '-a'");
    EXPECT_EQ(eval("a + b", two(i(int_max), i(0))), i(int_max));
    EXPECT_EQ(eval("a + b", two(i(int_min), i(int_max))), i(-1));
    EXPECT_EQ(eval("a - b", two(i(-1), i(int_max))), i(int_min));
    EXPECT_EQ(eval("-a", two(i(int_max), null)), i(-int_max));

    // Multiplication, in every sign combination, on both sides of the limit:
    // 3037000499^2 fits in 64 bits and 3037000500^2 does not.
    for (const std::int64_t sign_a : {1, -1})
    {
        for (const std::int64_t sign_b : {1, -1})
        {
            const auto fits = eval("a * b", two(i(sign_a * 3037000499), i(sign_b * 3037000499)));
            EXPECT_EQ(fits, i(sign_a * sign_b * 9223372030926249001)) << sign_a << " " << sign_b;
            EXPECT_EQ(eval_error("a * b", two(i(sign_a * 3037000500), i(sign_b * 3037000500))),
                      "integer overflow in 'a * b'")
                << sign_a << " " << sign_b;
        }
    }
    EXPECT_EQ(eval_error("a * b", two(i(int_min), i(-1))), "integer overflow in 'a * b'");
    EXPECT_EQ(eval_error("a * b", two(i(-1), i(int_min))), "integer overflow in 'a * b'");
    EXPECT_EQ(eval("a * b", two(i(int_min), i(1))), i(int_min));
    EXPECT_EQ(eval("a * b", two(i(0), i(int_min))), i(0));
    EXPECT_EQ(eval("a * b", two(i(int_max), i(-1))), i(-int_max));
}

TEST(Evaluate, DivisionByZeroAndInfinityAreErrors)
{
    const auto divide_by = [](Value divisor) { return std::vector<Value>{i(1), std::move(divisor), null}; };
    EXPECT_EQ(eval_error("a / b", divide_by(i(0))), "division by zero in 'a / b'");
    EXPECT_EQ(eval_error("a / b", divide_by(d(0.0))), "division by zero in 'a / b'");
    EXPECT_EQ(eval_error("a / b", divide_by(d(-0.0))), "division by zero in 'a / b'");
    EXPECT_EQ(eval("a / b", divide_by(d(0.25))), d(4.0));
    EXPECT_EQ(eval_error("1e300 * 1e300"), "result out of range in '1e300 * 1e300'");
    EXPECT_EQ(eval_error("1e300 / 1e-300"), "result out of range in '1e300 / 1e-300'");
    EXPECT_EQ(eval_error("-1.7e308 - 1e308"), "result out of range in '-1.7e308 - 1e308'");
    EXPECT_EQ(eval_error("1.7e308 + 1e308"), "result out of range in '1.7e308 + 1e308'");
    EXPECT_EQ(eval_error("a + 1 / (b - b)", {i(1), i(3), null}), "division by zero in '1 / (b - b)'")
        << "the innermost failing part is quoted";
}

TEST(Evaluate, ErrorsQuoteTheExpressionAsWritten)
{
    EXPECT_EQ(eval_error("  a  /  ( b - 1 )  ", {i(1), i(1), null}), "division by zero in 'a  /  ( b - 1 )'");
}

TEST(Evaluate, NumbersCompareExactlyAcrossTypes)
{
    const auto two = [](Value x, Value y) { return std::vector<Value>{std::move(x), std::move(y), null}; };
    EXPECT_EQ(eval("1 == 1.0"), b(true));
    EXPECT_EQ(eval("-0.0 == 0"), b(true));
    EXPECT_EQ(eval("2 < 2.5"), b(true));
    EXPECT_EQ(eval("-2 > -2.5"), b(true));
    EXPECT_EQ(eval("2.5 >= 3"), b(false));
    // Converting the integer to double would round 2^53 + 1 to 2^53 and call these equal.
    EXPECT_EQ(eval("a == b", two(i(9007199254740993), d(9007199254740992.0))), b(false));
    EXPECT_EQ(eval("a > b", two(i(9007199254740993), d(9007199254740992.0))), b(true));
    EXPECT_EQ(eval("b < a", two(i(9007199254740993), d(9007199254740992.0))), b(true));
    EXPECT_EQ(eval("a == b", two(i(9007199254740992), d(9007199254740992.0))), b(true));
    // Doubles beyond the range of int64.
    EXPECT_EQ(eval("a < b", two(i(int_max), d(9223372036854775808.0))), b(true));
    EXPECT_EQ(eval("a > b", two(i(int_min), d(-9223372036854777856.0))), b(true));
    EXPECT_EQ(eval("a == b", two(i(int_min), d(-9223372036854775808.0))), b(true));
}

TEST(Evaluate, StringsCompareByteByByte)
{
    EXPECT_EQ(eval("'B' < 'a'"), b(true)) << "no case folding";
    EXPECT_EQ(eval("'z' < 'é'"), b(true)) << "UTF-8 bytes compare as unsigned";
    EXPECT_EQ(eval("'abc' < 'abd'"), b(true));
    EXPECT_EQ(eval("'ab' < 'abc'"), b(true));
    EXPECT_EQ(eval("'abc' == 'abc'"), b(true));
    EXPECT_EQ(eval("'abc' != 'ABC'"), b(true));
    EXPECT_EQ(eval("'b' >= 'a'"), b(true));
    EXPECT_EQ(eval("'a' <= 'a'"), b(true));
}

TEST(Evaluate, ContainsAndStartsWith)
{
    const std::vector<Value> message = {s("connection timeout after 30 s"), null, null};
    EXPECT_EQ(eval("a contains 'timeout'", message), b(true));
    EXPECT_EQ(eval("a contains 'Timeout'", message), b(false));
    EXPECT_EQ(eval("a starts_with 'connection'", message), b(true));
    EXPECT_EQ(eval("a starts_with 'timeout'", message), b(false));
    EXPECT_EQ(eval("a contains ''", message), b(true));
    EXPECT_EQ(eval("a starts_with ''", message), b(true));
    EXPECT_EQ(eval("'ab' contains 'abc'"), b(false));
}

TEST(Evaluate, Booleans)
{
    EXPECT_EQ(eval("true == true"), b(true));
    EXPECT_EQ(eval("true != false"), b(true));
    EXPECT_EQ(eval("!a", {b(false), null, null}), b(true));
}

TEST(Evaluate, MixedTypesAreAnErrorNotFalse)
{
    EXPECT_EQ(eval_error("a == 200", {s("200"), null, null}), "cannot apply '==' to string and int in 'a == 200'");
    EXPECT_EQ(eval_error("a < b", {b(true), b(false), null}), "cannot apply '<' to bool and bool in 'a < b'");
    EXPECT_EQ(eval_error("a + 1", {s("1"), null, null}), "cannot apply '+' to string and int in 'a + 1'");
    EXPECT_EQ(eval_error("a contains b", {s("1"), i(1), null}),
              "cannot apply 'contains' to string and int in 'a contains b'");
    EXPECT_EQ(eval_error("-a", {s("x"), null, null}), "cannot apply '-' to string in '-a'");
    EXPECT_EQ(eval_error("!a", {i(1), null, null}), "cannot apply '!' to int in '!a'");
    EXPECT_EQ(eval_error("a + b", {null, s("x"), null}), "cannot apply '+' to null and string in 'a + b'")
        << "null does not hide a type mismatch";
}

TEST(Evaluate, NullTestsWithEqualityAndPropagatesOtherwise)
{
    EXPECT_EQ(eval("a == null", {null, null, null}), b(true));
    EXPECT_EQ(eval("a == null", {i(0), null, null}), b(false));
    EXPECT_EQ(eval("a == null", {s(""), null, null}), b(false));
    EXPECT_EQ(eval("a != null", {i(0), null, null}), b(true));
    EXPECT_EQ(eval("null == null"), b(true));
    EXPECT_EQ(eval("a > 200", {null, null, null}), null);
    EXPECT_EQ(eval("a * 2", {null, null, null}), null);
    EXPECT_EQ(eval("a / 0", {null, null, null}), null) << "null, not division by zero";
    EXPECT_EQ(eval("-a", {null, null, null}), null);
    EXPECT_EQ(eval("!a", {null, null, null}), null);
    EXPECT_EQ(eval("a contains 'x'", {null, null, null}), null);
    EXPECT_EQ(eval("'x' starts_with a", {null, null, null}), null);
}

TEST(Evaluate, ThreeValuedLogic)
{
    struct Row
    {
        Value left;
        Value right;
        Value and_result;
        Value or_result;
    };
    const Row table[] = {
        {b(true), b(true), b(true), b(true)},   {b(true), b(false), b(false), b(true)},
        {b(false), b(true), b(false), b(true)}, {b(false), b(false), b(false), b(false)},
        {b(true), null, null, b(true)},         {null, b(true), null, b(true)},
        {b(false), null, b(false), null},       {null, b(false), b(false), null},
        {null, null, null, null},
    };
    for (const auto& row : table)
    {
        const std::vector<Value> fields = {row.left, row.right, null};
        EXPECT_EQ(eval("a && b", fields), row.and_result) << to_text(row.left) << " && " << to_text(row.right);
        EXPECT_EQ(eval("a || b", fields), row.or_result) << to_text(row.left) << " || " << to_text(row.right);
    }
}

TEST(Evaluate, AndOrEvaluateTheRightSideOnlyWhenNeeded)
{
    EXPECT_EQ(eval("a != 0 && 10 / a > 2", {i(0), null, null}), b(false));
    EXPECT_EQ(eval("a == 0 || 10 / a > 2", {i(0), null, null}), b(true));
    EXPECT_EQ(eval("false && a", {i(5), null, null}), b(false)) << "the right side is not looked at";
    EXPECT_EQ(eval("true || a", {i(5), null, null}), b(true));
    EXPECT_EQ(eval_error("true && 1 / a > 0", {i(0), null, null}), "division by zero in '1 / a'");
    EXPECT_EQ(eval_error("null || 1 / a > 0", {i(0), null, null}), "division by zero in '1 / a'");
    EXPECT_EQ(eval_error("a && true", {i(5), null, null}), "'&&' needs true, false or null, but got int in 'a && true'");
    EXPECT_EQ(eval_error("true && a", {i(5), null, null}), "'&&' needs true, false or null, but got int in 'true && a'");
    EXPECT_EQ(eval_error("false || a", {s("x"), null, null}),
              "'||' needs true, false or null, but got string in 'false || a'");
    EXPECT_EQ(eval_error("null && a", {d(1.5), null, null}),
              "'&&' needs true, false or null, but got double in 'null && a'");
}

TEST(Evaluate, TooFewFieldsIsAnError)
{
    const auto expression = compiled("c + 1");
    const std::vector<Value> two = {i(1), i(2)};
    EXPECT_EQ(expression.evaluate(two).error().message, "the expression reads field 3, but the record has only 2");
    EXPECT_EQ(expression.matches(two).error().message, "the expression reads field 3, but the record has only 2");
    EXPECT_EQ(compiled("1 + 1").evaluate({}).value(), i(2)) << "no fields needed";
}

// --- Checking before reading data -------------------------------------------------------------

TEST(Check, UnknownFieldsAreFoundBeforeReading)
{
    EXPECT_EQ(compile_error("latncy_ms > 200"),
              (Error{.message = "unknown field 'latncy_ms' (did you mean 'latency_ms'?)", .line = 0, .column = 1}));
    EXPECT_EQ(compile_error("a > 1 && Status == 'x'"),
              (Error{.message = "unknown field 'Status' (did you mean 'status'?)", .line = 0, .column = 10}));
    EXPECT_EQ(compile_error("zzz == 1"), (Error{.message = "unknown field 'zzz'", .line = 0, .column = 1}));
    EXPECT_EQ(compile_error("x", Schema(std::vector<Column>{})), (Error{.message = "unknown field 'x'", .line = 0, .column = 1}));
}

TEST(Check, SuggestionsPreferTheClosestName)
{
    const Schema schema = Schema::from_names({"count", "counts", "amount"});
    EXPECT_EQ(compile_error("countss", schema).message, "unknown field 'countss' (did you mean 'counts'?)");
    EXPECT_EQ(compile_error("countt", schema).message, "unknown field 'countt' (did you mean 'count'?)")
        << "a tie goes to the first column";
    EXPECT_EQ(compile_error("cont", schema).message, "unknown field 'cont' (did you mean 'count'?)");
    EXPECT_EQ(compile_error("price", schema).message, "unknown field 'price'");
}

TEST(Check, ForcedTypesAreCheckedBeforeReading)
{
    EXPECT_EQ(compile_error("name > 5"),
              (Error{.message = "cannot apply '>' to string and int", .line = 0, .column = 6}));
    EXPECT_EQ(compile_error("name + 1"), (Error{.message = "cannot apply '+' to string and int", .line = 0, .column = 6}))
        << "being null would be the only way for this to work";
    EXPECT_EQ(compile_error("active + a"),
              (Error{.message = "cannot apply '+' to bool and any type", .line = 0, .column = 8}));
    EXPECT_EQ(compile_error("-name"), (Error{.message = "cannot apply '-' to string", .line = 0, .column = 1}));
    EXPECT_EQ(compile_error("!count"), (Error{.message = "cannot apply '!' to int", .line = 0, .column = 1}));
    EXPECT_EQ(compile_error("'a' + 1"), (Error{.message = "cannot apply '+' to string and int", .line = 0, .column = 5}));
    EXPECT_EQ(compile_error("true < false"),
              (Error{.message = "cannot apply '<' to bool and bool", .line = 0, .column = 6}));
    EXPECT_EQ(compile_error("(name > 5) && a"),
              (Error{.message = "cannot apply '>' to string and int", .line = 0, .column = 7}));
    EXPECT_EQ(compile_error("count + 1 && active"),
              (Error{.message = "cannot apply '&&' to int and bool", .line = 0, .column = 11}));
    EXPECT_EQ(compile_error("null && 1"), (Error{.message = "cannot apply '&&' to null and int", .line = 0, .column = 6}));
}

TEST(Check, WhatTheSchemaCannotRuleOutIsAllowed)
{
    for (const std::string_view text : {"a > 5", "a + count", "a && active", "-a", "!a", "name == null",
                                        "count / price", "null + 1", "name contains a", "price * count > 1.5"})
    {
        EXPECT_TRUE(CompiledExpression::compile(text, typed()).has_value()) << text;
    }
}

TEST(Check, ResultTypes)
{
    using enum ValueType;
    EXPECT_EQ(compiled("1 + 2").type(), types({Int}));
    EXPECT_EQ(compiled("1 / 2").type(), types({Double}));
    EXPECT_EQ(compiled("a + b").type(), types({Null, Int, Double}));
    EXPECT_EQ(compiled("count + 1", typed()).type(), types({Null, Int}));
    EXPECT_EQ(compiled("count + price", typed()).type(), types({Null, Double}));
    EXPECT_EQ(compiled("count / 2", typed()).type(), types({Null, Double}));
    EXPECT_EQ(compiled("price > 1", typed()).type(), types({Null, Bool}));
    EXPECT_EQ(compiled("a == null").type(), types({Bool}));
    EXPECT_EQ(compiled("true && a").type(), types({Null, Bool}));
    EXPECT_EQ(compiled("name", typed()).type(), types({Null, String}));
    EXPECT_EQ(compiled("a").type(), TypeSet::any());
    EXPECT_EQ(compiled("-count", typed()).type(), types({Null, Int}));
    EXPECT_EQ(compiled("!null").type(), types({Null}));
    EXPECT_EQ(to_string(types({Null, Int, Double})), "null or int or double");
    EXPECT_EQ(to_string(TypeSet{}), "nothing");
}

TEST(Check, SyntaxErrorsComeThrough)
{
    EXPECT_EQ(compile_error("a == "),
              (Error{.message = "expected a value, a field name or '(', found the end of the expression",
                     .line = 0,
                     .column = 6}));
}

// --- Conditions ------------------------------------------------------------------------------

TEST(Condition, MustBeAbleToGiveABoolean)
{
    const auto error = CompiledExpression::compile_condition("count * 2", typed());
    ASSERT_FALSE(error.has_value());
    EXPECT_EQ(error.error(),
              (Error{.message = "a condition must give true or false, but this expression gives null or int",
                     .line = 0,
                     .column = 1}));
    EXPECT_EQ(CompiledExpression::compile_condition("  'x'", typed()).error().column, 3U);
    EXPECT_EQ(CompiledExpression::compile_condition("latency_ms * 2", typed()).error().message,
              "a condition must give true or false, but this expression gives null or int or double")
        << "the example in docs/EXPRESSIONS.md";
    EXPECT_FALSE(CompiledExpression::compile_condition("null", typed()).has_value());
    EXPECT_FALSE(CompiledExpression::compile_condition("zzz", typed()).has_value());
    for (const std::string_view text : {"count > 1", "a", "active", "true", "!active || name == null"})
    {
        EXPECT_TRUE(CompiledExpression::compile_condition(text, typed()).has_value()) << text;
    }
}

TEST(Condition, OnlyTrueKeepsARecord)
{
    const auto condition = std::move(CompiledExpression::compile_condition("a", inferred())).value();
    EXPECT_TRUE(condition.matches(std::vector<Value>{b(true), null, null}).value());
    EXPECT_FALSE(condition.matches(std::vector<Value>{b(false), null, null}).value());
    EXPECT_FALSE(condition.matches(std::vector<Value>{null, null, null}).value());
    const auto error = condition.matches(std::vector<Value>{s("yes"), null, null});
    ASSERT_FALSE(error.has_value());
    EXPECT_EQ(error.error(), (Error{.message = "a condition must give true or false, but gave string", .line = 0, .column = 0}));
    EXPECT_TRUE(condition.matches(std::vector<Value>{b(true)}).value()) << "only field 1 is needed";
}

// --- The checker and the evaluator agree --------------------------------------------------------

// For every operator and every pair of literal types, checking accepts exactly the pairs that
// evaluation accepts, and evaluation gives one of the types checking predicted.
TEST(Agreement, CheckerAndEvaluatorAcceptTheSameTypes)
{
    const std::vector<std::pair<std::string, Value>> samples = {
        {"null", null}, {"true", b(true)}, {"3", i(3)}, {"2.5", d(2.5)}, {"'x'", s("x")}};
    int checked = 0;
    for (const std::string op :
         {"||", "&&", "==", "!=", "<", "<=", ">", ">=", "contains", "starts_with", "+", "-", "*", "/"})
    {
        for (const auto& [left_text, left] : samples)
        {
            for (const auto& [right_text, right] : samples)
            {
                const std::string text = left_text + " " + op + " " + right_text;
                const auto from_literals = CompiledExpression::compile(text, inferred());
                const auto from_fields = compiled("a " + op + " b").evaluate(std::vector<Value>{left, right, null});
                if (from_literals)
                {
                    ASSERT_TRUE(from_fields.has_value()) << text << ": " << from_fields.error().message;
                    EXPECT_TRUE(from_literals.value().type().contains(from_fields.value().type())) << text;
                    const auto evaluated = from_literals.value().evaluate({});
                    ASSERT_TRUE(evaluated.has_value()) << text;
                    EXPECT_EQ(evaluated.value(), from_fields.value()) << text;
                }
                else if ((op == "&&" && left_text == "false") || (op == "||" && left_text == "true"))
                {
                    // The checker rejects `true || 3`; evaluation never looks at the right side.
                    ASSERT_TRUE(from_fields.has_value()) << text;
                    EXPECT_EQ(from_fields.value(), left) << text;
                }
                else
                {
                    ASSERT_FALSE(from_fields.has_value()) << text << " was rejected by the checker only";
                    const bool type_error = from_fields.error().message.starts_with("cannot apply") ||
                                            from_fields.error().message.find("needs true") != std::string::npos;
                    EXPECT_TRUE(type_error) << text << ": " << from_fields.error().message;
                }
                ++checked;
            }
        }
    }
    for (const std::string op : {"!", "-"})
    {
        for (const auto& [operand_text, operand] : samples)
        {
            const auto from_literal = CompiledExpression::compile(op + operand_text, inferred());
            const auto from_field = compiled(op + "a").evaluate(std::vector<Value>{operand, null, null});
            EXPECT_EQ(from_literal.has_value(), from_field.has_value()) << op << operand_text;
            if (from_literal && from_field)
            {
                EXPECT_TRUE(from_literal.value().type().contains(from_field.value().type())) << op << operand_text;
            }
            ++checked;
        }
    }
    EXPECT_EQ(checked, 14 * 25 + 2 * 5);
}

// --- Limits and threads ------------------------------------------------------------------------

TEST(Evaluate, TheDeepestExpressionTheParserAllowsEvaluatesOnAThread)
{
    // "-1+1+...+1" is 1000 tokens: the longest expression, and as deep a tree as the limits allow.
    std::string text = "-1";
    while (text.size() < 1000)
    {
        text += "+1";
    }
    const auto expression = compiled(text);
    std::optional<Value> result;
    // A secondary thread, whose stack can be smaller than the main thread's (512 KiB on macOS).
    std::thread([&] { result = expression.evaluate({}).value(); }).join();
    EXPECT_EQ(result, i(498));
}

TEST(Evaluate, OneCompiledExpressionIsSharedByThreads)
{
    const auto filter =
        std::move(CompiledExpression::compile_condition("a contains 'x' && b * 2 > 10", inferred())).value();
    const auto record = [](std::int64_t n) {
        return std::vector<Value>{s(n % 3 == 0 ? "xyz" : "abc"), i(n), null};
    };
    constexpr std::int64_t records = 10000;
    std::int64_t expected = 0;
    for (std::int64_t n = 0; n < records; ++n)
    {
        expected += (n % 3 == 0 && n * 2 > 10) ? 1 : 0;
    }

    std::vector<std::int64_t> counts(4, 0);
    std::vector<std::thread> threads;
    for (std::size_t t = 0; t < counts.size(); ++t)
    {
        threads.emplace_back([&, t] {
            for (std::int64_t n = 0; n < records; ++n)
            {
                counts[t] += filter.matches(record(n)).value() ? 1 : 0;
            }
        });
    }
    for (auto& thread : threads)
    {
        thread.join();
    }
    for (const std::int64_t count : counts)
    {
        EXPECT_EQ(count, expected);
    }
}

} // namespace
} // namespace dataflow::expr
