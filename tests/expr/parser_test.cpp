#include <dataflow/expr/parser.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace dataflow::expr
{
namespace
{

// The fully parenthesized form shows exactly how the parser grouped the expression.
std::string grouped(std::string_view text)
{
    const auto expression = parse_expression(text);
    if (!expression)
    {
        ADD_FAILURE() << "column " << expression.error().column << ": " << expression.error().message << "\n  in: "
                      << text;
        return {};
    }
    return to_string(expression.value());
}

Error parse_error(std::string_view text)
{
    const auto expression = parse_expression(text);
    if (expression)
    {
        ADD_FAILURE() << "expected an error for: " << text << " (parsed as " << to_string(expression.value()) << ")";
        return {};
    }
    return expression.error();
}

TEST(Parser, Literals)
{
    EXPECT_EQ(grouped("42"), "42");
    EXPECT_EQ(grouped("1.5"), "1.5");
    EXPECT_EQ(grouped("2e3"), "2000.0");
    EXPECT_EQ(grouped("'error'"), "'error'");
    EXPECT_EQ(grouped("true"), "true");
    EXPECT_EQ(grouped("false"), "false");
    EXPECT_EQ(grouped("null"), "null");
    EXPECT_EQ(grouped("status"), "status");
}

TEST(Parser, TheRequirementsExample)
{
    EXPECT_EQ(grouped("status == 'error' && latency_ms > 200"), "((status == 'error') && (latency_ms > 200))");
}

TEST(Parser, Precedence)
{
    EXPECT_EQ(grouped("a || b && c"), "(a || (b && c))");
    EXPECT_EQ(grouped("a && b || c"), "((a && b) || c)");
    EXPECT_EQ(grouped("a == 1 && b"), "((a == 1) && b)");
    EXPECT_EQ(grouped("a + b * c > 10 && !done"), "(((a + (b * c)) > 10) && (!done))");
    EXPECT_EQ(grouped("a * b + c"), "((a * b) + c)");
    EXPECT_EQ(grouped("a - b < c / d"), "((a - b) < (c / d))");
    EXPECT_EQ(grouped("-a * b"), "((-a) * b)");
    EXPECT_EQ(grouped("!a == b"), "((!a) == b)");
    EXPECT_EQ(grouped("message contains 'x' || path starts_with '/api'"),
              "((message contains 'x') || (path starts_with '/api'))");
    EXPECT_EQ(grouped("a + 1 contains b"), "((a + 1) contains b)");
}

TEST(Parser, LeftAssociativity)
{
    EXPECT_EQ(grouped("a - b - c"), "((a - b) - c)");
    EXPECT_EQ(grouped("a / b / c"), "((a / b) / c)");
    EXPECT_EQ(grouped("a || b || c"), "((a || b) || c)");
    EXPECT_EQ(grouped("a && b && c"), "((a && b) && c)");
}

TEST(Parser, UnaryOperatorsNest)
{
    EXPECT_EQ(grouped("!!a"), "(!(!a))");
    EXPECT_EQ(grouped("--5"), "(-(-5))");
    EXPECT_EQ(grouped("a - -b"), "(a - (-b))");
    EXPECT_EQ(grouped("!-a"), "(!(-a))");
}

TEST(Parser, ParenthesesOverridePrecedence)
{
    EXPECT_EQ(grouped("(a + b) * c"), "((a + b) * c)");
    EXPECT_EQ(grouped("!(a > 1 || b)"), "(!((a > 1) || b))");
    EXPECT_EQ(grouped("((((a))))"), "a");
    EXPECT_EQ(grouped("(1 < x) == true"), "((1 < x) == true)") << "a comparison in parentheses is a value";
}

TEST(Parser, EveryComparisonOperator)
{
    for (const std::string op : {"==", "!=", "<", "<=", ">", ">=", "contains", "starts_with"})
    {
        EXPECT_EQ(grouped("a " + op + " b"), "(a " + op + " b)");
    }
}

TEST(Parser, NamesAndStringsPrintBackSafely)
{
    EXPECT_EQ(grouped("`latency, ms` > 1"), "(`latency, ms` > 1)");
    for (const std::string keyword : {"true", "false", "null", "contains", "starts_with"})
    {
        EXPECT_EQ(grouped("`" + keyword + "`"), "`" + keyword + "`") << "a field named like a keyword";
    }
    EXPECT_EQ(grouped("`a``b`"), "`a``b`");
    EXPECT_EQ(grouped("http.status"), "http.status");
    EXPECT_EQ(grouped(R"(x == "it's \"q\"\n")"), R"((x == 'it\'s "q"\n'))");
}

// Printing then parsing gives the same tree: the printed form is a faithful view of it.
TEST(Parser, PrintedFormParsesBackToTheSameTree)
{
    for (const std::string_view text :
         {"status == 'error' && latency_ms > 200", "!(a || b) && -c * (d + 1.5e-3) >= 0", "`x y` contains 'a\\tb'",
          "a - -b - --c", "null == x || true != y", "`a``b` starts_with '\\\\'"})
    {
        const std::string once = grouped(text);
        EXPECT_EQ(grouped(once), once) << text;
    }
}

TEST(Parser, SpansCoverTheSourceOfEachNode)
{
    const std::string text = "x + (y * 2)";
    const auto expression = parse_expression(text).value();
    EXPECT_EQ(expression.span, (Span{.offset = 0, .length = text.size()}));
    const auto& sum = std::get<Binary>(expression.node);
    EXPECT_EQ(sum.left->span, (Span{.offset = 0, .length = 1}));
    EXPECT_EQ(sum.right->span, (Span{.offset = 4, .length = 7})) << "includes the parentheses";
    const auto& product = std::get<Binary>(sum.right->node);
    EXPECT_EQ(product.right->span, (Span{.offset = 9, .length = 1}));
}

TEST(Parser, SyntaxErrorsSayWhatAndWhere)
{
    struct Case
    {
        std::string_view text;
        std::string message;
        std::uint64_t column;
    };
    const Case cases[] = {
        {"", "expected an expression", 1},
        {"   ", "expected an expression", 4},
        {"a == ", "expected a value, a field name or '(', found the end of the expression", 6},
        {"status == 'error' && && latency_ms > 200", "expected a value, a field name or '(', found '&&'", 22},
        {"* a", "expected a value, a field name or '(', found '*'", 1},
        {"(a > 1", "expected ')' to close the '(' at column 1, found the end of the expression", 7},
        {"(a > 1 b)", "expected ')' to close the '(' at column 1, found a field name", 8},
        {"a > 1)", "unexpected ')' without a matching '('", 6},
        {"a b", "expected an operator, found a field name", 3},
        {"a == 1 'x'", "expected an operator, found a string", 8},
        {"1 < x < 5", "comparisons cannot be chained; combine them with &&", 7},
        {"a == b == c", "comparisons cannot be chained; combine them with &&", 8},
        {"()", "expected a value, a field name or '(', found ')'", 2},
        {"a = 1", "unexpected '='; did you mean '=='?", 3},
    };
    for (const auto& c : cases)
    {
        EXPECT_EQ(parse_error(c.text), (Error{.message = c.message, .line = 0, .column = c.column})) << c.text;
    }
}

TEST(Parser, NestingDeeperThanTheLimitIsAnError)
{
    const std::string at_limit = std::string(max_nesting_depth, '(') + "a" + std::string(max_nesting_depth, ')');
    EXPECT_EQ(grouped(at_limit), "a");

    const std::string too_deep = std::string(max_nesting_depth + 1, '(') + "a" + std::string(max_nesting_depth + 1, ')');
    EXPECT_EQ(parse_error(too_deep),
              (Error{.message = "expression nested too deeply (more than 64 levels)", .line = 0, .column = 65}));

    EXPECT_EQ(parse_error(std::string(max_nesting_depth + 1, '!') + "a").message,
              "expression nested too deeply (more than 64 levels)");
    EXPECT_TRUE(parse_expression(std::string(max_nesting_depth, '-') + "1").has_value());
}

TEST(Parser, DepthCountsNestingNotSiblings)
{
    // 100 groups side by side are 1 level deep, not 100.
    std::string text = "(a)";
    for (int i = 1; i < 100; ++i)
    {
        text += "+(!a)";
    }
    EXPECT_TRUE(parse_expression(text).has_value());
}

TEST(Parser, TenThousandParenthesesAreAnErrorNotACrash)
{
    const auto result = parse_expression(std::string(10000, '('));
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().message, "expression too long (more than 1000 tokens)");
}

TEST(Parser, MoreThanTheTokenLimitIsAnError)
{
    // "-1+1+...+1": exactly the maximum number of tokens (one character each) parses.
    std::string text = "-1";
    while (text.size() < max_expression_tokens)
    {
        text += "+1";
    }
    ASSERT_EQ(text.size(), max_expression_tokens);
    const auto longest = parse_expression(text);
    ASSERT_TRUE(longest.has_value());
    // The deepest tree the limits allow can be printed and freed (both recurse once per level):
    // the input, plus "(" and ")" around the negation, plus "(", ")" and two spaces per addition.
    EXPECT_EQ(to_string(longest.value()).size(), 1000U + 2U + 4U * 499U);

    // One token more is an error at that token.
    EXPECT_EQ(parse_error(text + "-"),
              (Error{.message = "expression too long (more than 1000 tokens)", .line = 0, .column = 1001}));
}

TEST(DescribeError, PutsACaretUnderTheColumn)
{
    const std::string text = "status == 'error' && && latency_ms > 200";
    EXPECT_EQ(describe_error(text, parse_error(text)),
              "status == 'error' && && latency_ms > 200\n"
              "                     ^ expected a value, a field name or '(', found '&&'");
}

TEST(DescribeError, KeepsTheCaretAlignedAcrossLineBreaksAndTabs)
{
    EXPECT_EQ(describe_error("a\n\t= 1", Error{.message = "m", .line = 0, .column = 4}), "a  = 1\n   ^ m");
}

TEST(DescribeError, WithoutAColumnItIsJustTheMessage)
{
    EXPECT_EQ(describe_error("x", Error{.message = "m", .line = 0, .column = 0}), "m");
}

} // namespace
} // namespace dataflow::expr
