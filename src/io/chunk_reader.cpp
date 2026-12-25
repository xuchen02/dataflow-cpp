#include <dataflow/io/chunk_reader.hpp>

#include <stdexcept>
#include <string_view>
#include <utility>

namespace dataflow
{

void validate(const ChunkOptions& options)
{
    if (options.block_size == 0 || options.target_chunk_size == 0)
    {
        throw std::invalid_argument("the block size and the chunk size must be greater than zero");
    }
    if (options.max_chunk_size < options.target_chunk_size)
    {
        throw std::invalid_argument("the maximum chunk size cannot be smaller than the target chunk size");
    }
    validate(options.csv);
}

ChunkReader::ChunkReader(std::istream& input, ChunkOptions options) : input_(input), options_(options)
{
    validate(options_);
}

void ChunkReader::read_block()
{
    const std::size_t old_size = buffer_.size();
    buffer_.resize(old_size + options_.block_size);
    input_.read(buffer_.data() + old_size, static_cast<std::streamsize>(options_.block_size));
    if (input_.bad())
    {
        throw std::runtime_error("error while reading the input");
    }
    const auto got = static_cast<std::size_t>(input_.gcount());
    buffer_.resize(old_size + got);
    if (got == 0 || input_.eof())
    {
        at_end_ = true;
    }
}

// One byte of the state machine that mirrors CsvReader::next (src/io/csv_reader.cpp). A record
// boundary is the position right after the '\n' that ends a record.
void ChunkReader::step(char c, std::size_t position)
{
    const char delimiter = options_.csv.delimiter;
    if (c == '\n')
    {
        ++newlines_;
    }

    const auto end_of_record = [&] {
        state_ = State::FieldStart;
        boundary_ = position + 1;
        boundary_newlines_ = newlines_;
    };

    switch (state_)
    {
    case State::FieldStart:
    case State::Unquoted:
        if (c == '\n')
        {
            end_of_record();
        }
        else if (c == delimiter)
        {
            state_ = State::FieldStart;
        }
        else if (c == '\r')
        {
            state_ = State::CarriageReturn;
        }
        else if (c == '"')
        {
            // Opens a quoted field at the start of a field; anywhere else the reader rejects it.
            state_ = state_ == State::FieldStart ? State::Quoted : State::SkipToLineEnd;
        }
        else
        {
            state_ = State::Unquoted;
        }
        break;
    case State::Quoted:
        if (c == '"')
        {
            state_ = State::QuoteInQuoted;
        }
        break;
    case State::QuoteInQuoted:
        if (c == '"')
        {
            state_ = State::Quoted; // a doubled quote
        }
        else if (c == delimiter)
        {
            state_ = State::FieldStart;
        }
        else if (c == '\n')
        {
            end_of_record();
        }
        else if (c == '\r')
        {
            state_ = State::CarriageReturn;
        }
        else
        {
            state_ = State::SkipToLineEnd; // text after a closing quote
        }
        break;
    case State::CarriageReturn:
        if (c == '\n')
        {
            end_of_record();
        }
        else
        {
            state_ = State::SkipToLineEnd; // a \r without \n
        }
        break;
    case State::SkipToLineEnd:
        if (c == '\n')
        {
            end_of_record();
        }
        break;
    }
}

void ChunkReader::scan()
{
    for (; scanned_ < buffer_.size(); ++scanned_)
    {
        step(buffer_[scanned_], scanned_);
    }
}

TextChunk ChunkReader::take(std::size_t length, std::uint64_t newlines)
{
    TextChunk chunk{.sequence = sequence_++, .first_line = line_, .text = buffer_.substr(0, length)};
    buffer_.erase(0, length);
    line_ += newlines;

    // The state machine has scanned past the cut; its state still holds, positions shift.
    scanned_ -= length;
    newlines_ -= newlines;
    boundary_ = 0;
    boundary_newlines_ = 0;
    return chunk;
}

std::optional<TextChunk> ChunkReader::next()
{
    for (;;)
    {
        if (!bom_checked_)
        {
            // The mark is three bytes and blocks may be smaller: wait until they are all here.
            if (buffer_.size() < 3 && !at_end_)
            {
                read_block();
                continue;
            }
            buffer_.erase(0, buffer_.size() - strip_utf8_bom(buffer_).size());
            bom_checked_ = true;
        }

        scan();

        if (boundary_ > 0 && (buffer_.size() >= options_.target_chunk_size || at_end_))
        {
            return take(boundary_, boundary_newlines_);
        }
        if (at_end_)
        {
            if (buffer_.empty())
            {
                return std::nullopt;
            }
            // The rest has no final line break, or ends inside quotes: CsvReader reports the latter.
            return take(buffer_.size(), newlines_);
        }
        if (boundary_ == 0 && buffer_.size() >= options_.max_chunk_size)
        {
            throw CsvError("no record boundary within " + std::to_string(options_.max_chunk_size) +
                           " bytes from line " + std::to_string(line_) +
                           " (is a quoted field missing its closing quote?)");
        }
        read_block();
    }
}

} // namespace dataflow
