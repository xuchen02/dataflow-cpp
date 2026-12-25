#include <dataflow/expr/lexer.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace dataflow::expr
{
namespace
{

std::vector<TokenKind> kinds(std::string_view text)
{
    const auto tokens = tokenize(text);
    EXPECT_TRUE(tokens.has_value()) << (tokens ? "" : tokens.error().message);
    std::vector<TokenKind> result;
    if (tokens)
    {
        for (const auto& token : tokens.value())
        {
            result.push_back(token.kind);
        }
    }
    return result;
}

Token single(std::string_view text)
{
    const auto tokens = tokenize(text);
    EXPECT_TRUE(tokens.has_value()) << (tokens ? "" : tokens.error().message);
    EXPECT_EQ(tokens.value().size(), 2U) << "expected one token and End";
    return tokens.value().front();
}

Error lex_error(std::string_view text)
{
    const auto tokens = tokenize(text);
    EXPECT_FALSE(tokens.has_value()) << "expected an error for: " << text;
    return tokens ? Error{} : tokens.error();
}

TEST(Lexer, EveryOperator)
{
    using enum TokenKind;
    EXPECT_EQ(kinds("|| && ! == != < <= > >= + - * / ( )"),
              (std::vector<TokenKind>{Or, And, Not, Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual, Plus, Minus,
                                      Star, Slash, LeftParen, RightParen, End}));
}

TEST(Lexer, OperatorsNeedNoSpaces)
{
    using enum TokenKind;
    EXPECT_EQ(kinds("a<=-1&&!(b!=2)"), (std::vector<TokenKind>{Identifier, LessEqual, Minus, Integer, And, Not,
                                                               LeftParen, Identifier, NotEqual, Integer, RightParen,
                                                               End}));
}

TEST(Lexer, KeywordsAreLowercaseWholeWords)
{
    using enum TokenKind;
    EXPECT_EQ(kinds("true false null contains starts_with"),
              (std::vector<TokenKind>{True, False, Null, Contains, StartsWith, End}));
    EXPECT_EQ(kinds("TRUE nullable contains_x"), (std::vector<TokenKind>{Identifier, Identifier, Identifier, End}));
}

TEST(Lexer, FieldNames)
{
    EXPECT_EQ(single("http.status_code2").value, Value::string("http.status_code2"));
    EXPECT_EQ(single("_id").value, Value::string("_id"));
    EXPECT_EQ(single("`latency, ms`").value, Value::string("latency, ms"));
    EXPECT_EQ(single("`a``b`").value, Value::string("a`b"));
    EXPECT_EQ(single("`contains`").kind, TokenKind::Identifier) << "backticks make a keyword a field name";
    EXPECT_EQ(single("`señal`").value, Value::string("señal"));
}

TEST(Lexer, Strings)
{
    EXPECT_EQ(single("'error'").value, Value::string("error"));
    EXPECT_EQ(single("\"it's\"").value, Value::string("it's"));
    EXPECT_EQ(single(R"('a\'b\"c\\d\ne\tf')").value, Value::string("a'b\"c\\d\ne\tf"));
    EXPECT_EQ(single("''").value, Value::string(""));
    EXPECT_EQ(single("'señal'").value, Value::string("señal"));
}

TEST(Lexer, Numbers)
{
    EXPECT_EQ(single("200").value, Value::integer(200));
    EXPECT_EQ(single("0").value, Value::integer(0));
    EXPECT_EQ(single("9223372036854775807").value, Value::integer(std::numeric_limits<std::int64_t>::max()));
    EXPECT_EQ(single("1.5").value, Value::floating(1.5));
    EXPECT_EQ(single("2e3").value, Value::floating(2000.0));
    EXPECT_EQ(single("1.5E-3").value, Value::floating(0.0015));
    EXPECT_EQ(single("1e+2").kind, TokenKind::Double);
}

TEST(Lexer, SpansPointAtTheSourceText)
{
    const auto tokens = tokenize("  ab >=\n'x'").value();
    ASSERT_EQ(tokens.size(), 4U);
    EXPECT_EQ(tokens[0].span, (Span{.offset = 2, .length = 2}));
    EXPECT_EQ(tokens[1].span, (Span{.offset = 5, .length = 2}));
    EXPECT_EQ(tokens[2].span, (Span{.offset = 8, .length = 3}));
    EXPECT_EQ(tokens[3].span, (Span{.offset = 11, .length = 0}));
}

TEST(Lexer, EmptyAndBlankInputGiveOnlyEnd)
{
    EXPECT_EQ(kinds(""), std::vector<TokenKind>{TokenKind::End});
    EXPECT_EQ(kinds(" \t\r\n"), std::vector<TokenKind>{TokenKind::End});
}

TEST(Lexer, ErrorsSayWhatAndWhere)
{
    struct Case
    {
        std::string_view text;
        std::string message;
        std::uint64_t column;
    };
    const Case cases[] = {
        {"a = 1", "unexpected '='; did you mean '=='?", 3},
        {"a & b", "unexpected '&'; did you mean '&&'?", 3},
        {"a | b", "unexpected '|'; did you mean '||'?", 3},
        {"a @ b", "unexpected character '@'", 3},
        {"x \xC3\xA9", "unexpected byte 0xC3 (non-ASCII field names go in backticks)", 3},
        {"\x01", "unexpected byte 0x01 (non-ASCII field names go in backticks)", 1},
        {"x == 'abc", "unterminated string", 6},
        {"'abc\\", "unterminated string", 1},
        {"'a\\qb'", "unknown escape sequence '\\q'", 3},
        {"`abc", "unterminated quoted field name", 1},
        {"``", "empty field name", 1},
        {"99999999999999999999", "integer literal out of range", 1},
        {"1e999", "decimal literal out of range", 1},
        {"x > 12ab", "invalid number '12ab'", 5},
        {"1.", "invalid number '1.'", 1},
        {"1.x", "invalid number '1.x'", 1},
        {"1e", "invalid number '1e'", 1},
        {"1e+", "invalid number '1e+'", 1},
        {"a..b", "invalid field name 'a..b' (dots must separate name parts; quote unusual names in backticks)", 1},
        {"a.", "invalid field name 'a.' (dots must separate name parts; quote unusual names in backticks)", 1},
    };
    for (const auto& c : cases)
    {
        EXPECT_EQ(lex_error(c.text), (Error{.message = c.message, .line = 0, .column = c.column})) << c.text;
    }
}

TEST(Lexer, DescribesTokenKindsForMessages)
{
    EXPECT_EQ(describe(TokenKind::And), "'&&'");
    EXPECT_EQ(describe(TokenKind::Identifier), "a field name");
    EXPECT_EQ(describe(TokenKind::End), "the end of the expression");
}

} // namespace
} // namespace dataflow::expr
