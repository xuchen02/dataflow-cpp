#pragma once

#include <dataflow/core/result.hpp>
#include <dataflow/core/schema.hpp>
#include <dataflow/core/value.hpp>
#include <dataflow/expr/type_set.hpp>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dataflow::expr
{

/// An expression parsed and checked against a schema, ready to evaluate per record
/// (docs/EXPRESSIONS.md). Field names are resolved to column indices once, here, so evaluation
/// does no lookups and no allocations unless it reports an error.
///
/// Immutable after compilation, so one instance can be shared by every worker thread.
class CompiledExpression
{
public:
    /// Parses `text` and checks it against `schema`: syntax errors, unknown fields and operators
    /// applied to types they never accept are reported here, before any data is read, with the
    /// column in `text` where the problem is.
    [[nodiscard]] static Result<CompiledExpression> compile(std::string_view text, const Schema& schema);

    /// Like `compile`, and the expression must be able to give true or false (for `--filter`).
    [[nodiscard]] static Result<CompiledExpression> compile_condition(std::string_view text, const Schema& schema);

    CompiledExpression(CompiledExpression&&) noexcept;
    CompiledExpression& operator=(CompiledExpression&&) noexcept;
    CompiledExpression(const CompiledExpression&) = delete;
    CompiledExpression& operator=(const CompiledExpression&) = delete;
    ~CompiledExpression();

    /// The types the result may have.
    [[nodiscard]] TypeSet type() const noexcept;

    /// The text the expression was compiled from.
    [[nodiscard]] const std::string& source() const noexcept { return source_; }

    /// The value for one record, whose fields are in schema order. Errors depend on the values:
    /// division by zero, overflow, or (for columns without a forced type) mismatched types. They
    /// have no line or column: the caller knows which record it was.
    [[nodiscard]] Result<Value> evaluate(std::span<const Value> fields) const;

    /// Whether a filter keeps the record: only a `true` result does, `null` does not
    /// (docs/EXPRESSIONS.md). A result that is not a boolean or `null` is an error.
    [[nodiscard]] Result<bool> matches(std::span<const Value> fields) const;

    struct Node; ///< defined in src/expr/node.hpp

private:
    CompiledExpression(std::string source, std::vector<Node> nodes, std::size_t fields_needed);

    std::string source_;
    std::vector<Node> nodes_;   ///< children before parents: the root is the last node
    std::size_t fields_needed_; ///< one more than the highest column index used
};

} // namespace dataflow::expr
