#pragma once

#include <dataflow/core/result.hpp>
#include <dataflow/expr/expression.hpp>

#include <cstddef>
#include <string>
#include <string_view>

namespace dataflow::expr
{

/// Parentheses and unary operators nested deeper than this are an error, not a stack overflow.
/// Each level costs about a dozen parser frames. Measured on the 1 MiB main-thread stack of
/// Windows: MSVC Debug overflows above 159 levels and Release above 296, so 64 leaves nearly 2.5x
/// headroom (159 / 64) and is still far beyond any real filter.
inline constexpr std::size_t max_nesting_depth = 64;

/// Longer expressions are an error. Without parentheses, `1+1+1+...` still builds a tree as deep
/// as it is long, and freeing or printing a tree recurses once per level; this keeps that depth
/// far from any stack limit. Real filters are a few dozen tokens.
inline constexpr std::size_t max_expression_tokens = 1000;

/// Parses an expression (grammar in docs/EXPRESSIONS.md). An error's `column` is the 1-based byte
/// position where the problem starts.
[[nodiscard]] Result<Expression> parse_expression(std::string_view text);

/// The expression with a caret under the error, for the command line:
///
///     status == 'error' && && latency_ms > 200
///                          ^ expected a value, a field name or '(', found '&&'
[[nodiscard]] std::string describe_error(std::string_view text, const Error& error);

} // namespace dataflow::expr
