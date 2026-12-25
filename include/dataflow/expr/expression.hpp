#pragma once

#include <dataflow/core/value.hpp>
#include <dataflow/expr/lexer.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <variant>

namespace dataflow::expr
{

enum class UnaryOp : std::uint8_t
{
    Not,
    Negate,
};

enum class BinaryOp : std::uint8_t
{
    Or,
    And,
    Equal,
    NotEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
    Contains,
    StartsWith,
    Add,
    Subtract,
    Multiply,
    Divide,
};

/// The operator as written: "!", "-", "&&", "contains", ...
[[nodiscard]] std::string_view symbol(UnaryOp op) noexcept;
[[nodiscard]] std::string_view symbol(BinaryOp op) noexcept;

struct Expression;

/// Children are owned by their parent: the tree is freed in one go, with no cycles possible.
using ExpressionPtr = std::unique_ptr<Expression>;

struct Literal
{
    Value value;
};

struct Field
{
    std::string name;
};

struct Unary
{
    UnaryOp op;
    ExpressionPtr operand;
};

struct Binary
{
    BinaryOp op;
    ExpressionPtr left;
    ExpressionPtr right;
    Span op_span; ///< where the operator is, so that a type error can point at it
};

/// A node of the syntax tree, with the part of the source text it came from (for error messages
/// from type checking and evaluation).
struct Expression
{
    std::variant<Literal, Field, Unary, Binary> node;
    Span span;
};

/// The expression with every operation in parentheses, which shows how it was grouped:
/// `a + b * c` gives `(a + (b * c))`. The result parses back to the same tree.
[[nodiscard]] std::string to_string(const Expression& expression);

} // namespace dataflow::expr
