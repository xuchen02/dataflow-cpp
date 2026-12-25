#pragma once

#include <dataflow/core/schema.hpp>
#include <dataflow/core/value.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace dataflow
{

/// One row: its values in schema order, and the input line it started on (for error messages).
struct Record
{
    std::vector<Value> values;
    std::uint64_t line = 0;

    bool operator==(const Record&) const = default;
};

/// A batch of records processed together by one worker. `sequence` is the chunk's position in the
/// input, used to restore input order after parallel processing (ADR-002). The schema is shared,
/// immutable, by every chunk of the same input.
struct Chunk
{
    std::uint64_t sequence = 0;
    std::shared_ptr<const Schema> schema;
    std::vector<Record> records;
};

} // namespace dataflow
