#pragma once

#include <dataflow/io/csv.hpp>

#include <cstddef>
#include <cstdint>
#include <istream>
#include <optional>
#include <string>

namespace dataflow
{

/// Sizes that bound the reader's memory (NFR-5): at most about `max_chunk_size + block_size` bytes,
/// whatever the size of the input.
struct ChunkOptions
{
    std::size_t block_size = std::size_t{1} << 20;      ///< bytes read from the stream at a time
    std::size_t target_chunk_size = std::size_t{1} << 20; ///< a chunk is cut once it holds this much
    std::size_t max_chunk_size = std::size_t{64} << 20;  ///< no record boundary by then: an error
    CsvOptions csv;
};

/// Throws `std::invalid_argument` for a zero size or `max_chunk_size < target_chunk_size`.
void validate(const ChunkOptions& options);

/// Text holding whole records, ready for a `CsvReader`.
struct TextChunk
{
    std::uint64_t sequence = 0;   ///< 0, 1, 2, ... in input order (ADR-002)
    std::uint64_t first_line = 1; ///< line number of the first byte, for `CsvReader`
    std::string text;
};

/// Reads CSV text from a stream in blocks and cuts it into chunks that end on record boundaries.
///
/// The cut follows the same state machine as `CsvReader`, including how it recovers after a
/// malformed record, so a chunk starts exactly where the reader would start a record: a line
/// break inside quotes is never a cut, and malformed input does not shift later cuts. Reading the
/// chunks one by one gives the same records and errors as reading the whole text at once.
class ChunkReader
{
public:
    /// Throws `std::invalid_argument` for invalid options. A UTF-8 byte order mark at the start of
    /// the stream is removed.
    explicit ChunkReader(std::istream& input, ChunkOptions options = {});

    /// The next chunk, or nothing at the end of the input. Throws `CsvError` if no record boundary
    /// appears within `max_chunk_size` bytes (usually an unterminated quote), and
    /// `std::runtime_error` if the stream fails.
    [[nodiscard]] std::optional<TextChunk> next();

private:
    enum class State : std::uint8_t
    {
        FieldStart,     // at the start of a field
        Unquoted,       // inside an unquoted field
        Quoted,         // inside a quoted field
        QuoteInQuoted,  // after a quote inside a quoted field: closing, or the first of ""
        CarriageReturn, // after a \r outside quotes: a line end only if \n follows
        SkipToLineEnd,  // the record is malformed; CsvReader resumes after the next \n
    };

    void read_block();
    void scan();
    void step(char c, std::size_t position);
    [[nodiscard]] TextChunk take(std::size_t length, std::uint64_t newlines);

    std::istream& input_;
    ChunkOptions options_;
    std::string buffer_;
    bool at_end_ = false;
    bool bom_checked_ = false;

    State state_ = State::FieldStart;
    std::size_t scanned_ = 0;       // bytes of buffer_ already fed to the state machine
    std::uint64_t newlines_ = 0;    // '\n' among them
    std::size_t boundary_ = 0;      // the last record boundary in buffer_ (0: none yet)
    std::uint64_t boundary_newlines_ = 0;

    std::uint64_t sequence_ = 0;
    std::uint64_t line_ = 1;
};

} // namespace dataflow
