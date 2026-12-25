#pragma once

#include <dataflow/core/record.hpp>
#include <dataflow/core/result.hpp>
#include <dataflow/core/schema.hpp>
#include <dataflow/core/value.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace dataflow
{

enum class LineEnding : std::uint8_t
{
    Lf,   ///< "\n"
    CrLf, ///< "\r\n"
};

/// CSV dialect (docs/FORMATS.md). Reading accepts both line endings; `line_ending` is for writing.
struct CsvOptions
{
    char delimiter = ',';
    LineEnding line_ending = LineEnding::Lf;
};

/// Throws `std::invalid_argument` if the delimiter is `"`, `\r` or `\n`.
void validate(const CsvOptions& options);

/// The input cannot be read as CSV at all (no header, malformed header): it stops the run.
/// Problems in a single data record are `Error` values instead (ADR-004).
class CsvError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// One field as it appeared in the input, with quotes removed and doubled quotes undone.
struct CsvField
{
    std::string text;
    bool quoted = false;
};

/// The fields of one record. Reused from record to record, so its strings keep their capacity and
/// a steady stream of records does not allocate once the longest record has been seen.
class CsvRow
{
public:
    [[nodiscard]] std::size_t size() const noexcept { return count_; }
    /// Throws `std::out_of_range` past `size()` (the row keeps older fields for reuse beyond it).
    [[nodiscard]] const CsvField& operator[](std::size_t index) const
    {
        if (index >= count_)
        {
            throw std::out_of_range("CSV field index out of range");
        }
        return fields_[index];
    }
    /// The line the record starts on (1-based).
    [[nodiscard]] std::uint64_t line() const noexcept { return line_; }

private:
    friend class CsvReader;

    CsvField& append();

    std::vector<CsvField> fields_;
    std::size_t count_ = 0;
    std::uint64_t line_ = 0;
};

/// Reads records one at a time from text that holds whole records (one file, or one chunk of it,
/// #7). It only reads the text it was given: malformed input can never make it read past the end.
class CsvReader
{
public:
    /// `first_line` is the line number of the first byte of `text`, for error messages when `text`
    /// is a chunk from the middle of a file. Throws `std::invalid_argument` for invalid options.
    explicit CsvReader(std::string_view text, CsvOptions options = {}, std::uint64_t first_line = 1);

    /// Reads the next record into `row`. `true`: a record was read; `false`: end of input; an error:
    /// the record is malformed, and reading resumes at the next line.
    [[nodiscard]] Result<bool> next(CsvRow& row);

private:
    [[nodiscard]] Error fail(std::string message);
    [[nodiscard]] std::uint64_t column() const noexcept;
    [[nodiscard]] bool at_line_end() const noexcept;
    void consume_line_end() noexcept;

    std::string_view text_;
    char delimiter_;
    std::size_t pos_ = 0;
    std::size_t line_start_ = 0;
    std::uint64_t line_;
};

/// `text` without a leading UTF-8 byte order mark, if it has one.
[[nodiscard]] std::string_view strip_utf8_bom(std::string_view text) noexcept;

/// Reads the header record and builds the schema from it. Throws `CsvError` for an empty input or
/// a malformed header, and `SchemaError` for duplicate column names.
[[nodiscard]] Schema read_csv_header(CsvReader& reader);

/// Turns a row into a record of `schema`: the field count must match, and each field must convert
/// to its column's forced type, if it has one.
[[nodiscard]] Result<Record> to_record(const CsvRow& row, const Schema& schema);

/// Appends CSV text to a string, quoting only where needed (docs/FORMATS.md).
class CsvWriter
{
public:
    /// Throws `std::invalid_argument` for invalid options.
    explicit CsvWriter(CsvOptions options = {});

    void write_header(std::string& out, const Schema& schema) const;
    void write_record(std::string& out, std::span<const Value> values) const;

private:
    void write_field(std::string& out, std::string_view text, bool always_quote) const;
    void end_record(std::string& out) const;

    CsvOptions options_;
};

} // namespace dataflow
