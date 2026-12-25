#pragma once

// Internal to the expression library: the compiled form shared by type_check.cpp and evaluate.cpp.

#include <dataflow/core/value.hpp>
#include <dataflow/expr/compiled_expression.hpp>
#include <dataflow/expr/expression.hpp>
#include <dataflow/expr/lexer.hpp>
#include <dataflow/expr/type_set.hpp>

#include <cstddef>
#include <cstdint>

namespace dataflow::expr
{

/// One operation of a compiled expression. Nodes live in one vector with children before their
/// parent, so a child is referred to by its index: no pointers, and one allocation for the tree.
struct CompiledExpression::Node
{
    enum class Kind : std::uint8_t
    {
        Literal,
        Field,
        Unary,
        Binary,
    };

    Kind kind = Kind::Literal;
    UnaryOp unary_op = UnaryOp::Not;
    BinaryOp binary_op = BinaryOp::Or;
    std::size_t left = 0;  ///< operand of a unary node, left operand of a binary node
    std::size_t right = 0; ///< right operand of a binary node
    std::size_t field = 0; ///< column index of a field node
    Value literal;         ///< value of a literal node
    Span span;             ///< source text of the whole node, quoted in evaluation errors
    TypeSet type;          ///< the types the node may give
};

/// What `op` gives for operands of these types; empty if the operator does not accept them.
/// The single source of truth for both the checker and the evaluator (docs/EXPRESSIONS.md).
[[nodiscard]] TypeSet result_types(UnaryOp op, ValueType operand) noexcept;
[[nodiscard]] TypeSet result_types(BinaryOp op, ValueType left, ValueType right) noexcept;

} // namespace dataflow::expr
