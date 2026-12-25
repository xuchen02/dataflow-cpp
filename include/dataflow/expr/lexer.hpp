#pragma once

#include <dataflow/core/result.hpp>
#include <dataflow/core/value.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace dataflow::expr
{

/// Where something is in the expression text: a byte offset (0-based) and length.
struct Span
{
    std::size_t offset = 0;
    std::size_t length = 0;

    bool operator==(const Span&) const = default;
};

enum class TokenKind : std::uint8_t
{
    Identifier, ///< a field name, bare or in backticks
    String,
    Integer,
    Double,
    True,
    False,
    Null,
    Contains,
    StartsWith,
    Or,           ///< ||
    And,          ///< &&
    Not,          ///< !
    Equal,        ///< ==
    NotEqual,     ///< !=
    Less,         ///< <
    LessEqual,    ///< <=
    Greater,      ///< >
    GreaterEqual, ///< >=
    Plus,
    Minus,
    Star,
    Slash,
    LeftParen,
    RightParen,
    End, ///< the end of the expression
};

/// How a token kind is shown in error messages: "'&&'", "a string", "the end of the expression".
[[nodiscard]] std::string_view describe(TokenKind kind) noexcept;

struct Token
{
    TokenKind kind = TokenKind::End;
    Span span;
    /// The name of an identifier (backticks removed), the content of a string (escapes undone),
    /// or the parsed number. Empty for other kinds.
    Value value;

    bool operator==(const Token&) const = default;
};

/// Splits an expression into tokens, ending with an `End` token. An error's `column` is the
/// 1-based byte position of the problem (docs/EXPRESSIONS.md); its `line` is 0.
[[nodiscard]] Result<std::vector<Token>> tokenize(std::string_view text);

} // namespace dataflow::expr
