#pragma once

#include <dataflow/core/result.hpp>
#include <dataflow/core/schema.hpp>
#include <dataflow/core/value.hpp>

#include <string_view>

namespace dataflow
{

/// The value a field's text infers to. Never fails: text that is nothing else is a string.
/// The rules are listed in docs/DATA_MODEL.md.
[[nodiscard]] Value infer_value(std::string_view text);

/// Convert text to a forced type, or explain why it does not convert. An empty text is null for
/// every type.
[[nodiscard]] Result<Value> convert_value(std::string_view text, ValueType type);

/// A field of `column`: converted when the column has a forced type, inferred otherwise.
[[nodiscard]] Result<Value> parse_field(const Column& column, std::string_view text);

} // namespace dataflow
