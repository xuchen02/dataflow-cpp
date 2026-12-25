#include <dataflow/io/chunk_reader.hpp>
#include <dataflow/io/csv.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <ios>
#include <random>
#include <sstream>
#include <stdexcept>
#include <streambuf>
#include <string>
#include <string_view>
#include <vector>

namespace dataflow
{
namespace
{

// Every outcome of reading text with CsvReader, as comparable strings:
// "R<line>:field|field|..." for a record, "E<line>:<column>:<message>" for an error.
void read_outcomes(std::string_view text, std::uint64_t first_line, std::vector<std::string>& outcomes)
{
    CsvReader reader(text, {}, first_line);
    CsvRow row;
    for (;;)
    {
        const auto result = reader.next(row);
        if (!result)
        {
            const auto& e = result.error();
            outcomes.push_back("E" + std::to_string(e.line) + ":" + std::to_string(e.column) + ":" + e.message);
            continue;
        }
        if (!result.value())
        {
            return;
        }
        std::string outcome = "R" + std::to_string(row.line()) + ":";
        for (std::size_t i = 0; i < row.size(); ++i)
        {
            outcome += (i > 0 ? "|" : "") + row[i].text;
        }
        outcomes.push_back(std::move(outcome));
    }
}

std::vector<TextChunk> read_chunks(const std::string& text, ChunkOptions options)
{
    std::istringstream input(text);
    ChunkReader reader(input, options);
    std::vector<TextChunk> chunks;
    while (auto chunk = reader.next())
    {
        chunks.push_back(std::move(*chunk));
    }
    return chunks;
}

// The property the pipeline relies on: chunk by chunk gives what the whole text gives, and the
// chunks are the input, in order, cut only after a line break.
void expect_same_as_whole_text(const std::string& text, ChunkOptions options)
{
    std::vector<std::string> expected;
    read_outcomes(strip_utf8_bom(text), 1, expected);

    const auto chunks = read_chunks(text, options);
    std::vector<std::string> actual;
    std::string joined;
    for (std::size_t i = 0; i < chunks.size(); ++i)
    {
        const auto& chunk = chunks[i];
        ASSERT_EQ(chunk.sequence, i);
        ASSERT_FALSE(chunk.text.empty());
        if (i + 1 < chunks.size())
        {
            ASSERT_EQ(chunk.text.back(), '\n') << "chunk " << i << " is not cut after a line break";
        }
        read_outcomes(chunk.text, chunk.first_line, actual);
        joined += chunk.text;
    }
    ASSERT_EQ(joined, strip_utf8_bom(text));
    ASSERT_EQ(actual, expected) << "block " << options.block_size << ", target " << options.target_chunk_size
                                << ", input " << testing::PrintToString(text);
}

ChunkOptions sizes(std::size_t block, std::size_t target)
{
    return ChunkOptions{.block_size = block, .target_chunk_size = target, .max_chunk_size = std::size_t{1} << 20,
                        .csv = {}};
}

// Every hazard at once: line breaks and doubled quotes inside quotes, CRLF, blank lines, empty
// fields, every kind of malformed record, and a record without a final line break.
const std::string tricky = "id,\"note\"\r\n"
                           "1,\"two\nlines\"\n"
                           "\n"
                           "2,\"say \"\"hi\"\"\"\r\n"
                           "3,bad\"quote\n"
                           "4,\"closed\"x\n"
                           "5,lone\rcr\n"
                           ",\r\n"
                           "6,\"\"\"\n\"\"\"\n"
                           "7,\"\r\n\"\n"
                           "8,last";

TEST(ChunkReader, EveryBlockSizeAndTargetGivesTheWholeTextResult)
{
    for (std::size_t block = 1; block <= tricky.size() + 1; ++block)
    {
        for (const std::size_t target : {std::size_t{1}, std::size_t{2}, std::size_t{5}, std::size_t{17},
                                         tricky.size(), tricky.size() * 2})
        {
            expect_same_as_whole_text(tricky, sizes(block, target));
            if (testing::Test::HasFatalFailure())
            {
                return;
            }
        }
    }
}

TEST(ChunkReader, RandomInputsGiveTheWholeTextResult)
{
    constexpr std::string_view alphabet = "ab,\"\n\r";
    std::mt19937 random(7);
    std::uniform_int_distribution<std::size_t> pick(0, alphabet.size() - 1);
    std::uniform_int_distribution<std::size_t> length(0, 30);

    for (int iteration = 0; iteration < 3000; ++iteration)
    {
        std::string text(length(random), ' ');
        for (auto& c : text)
        {
            c = alphabet[pick(random)];
        }
        for (const std::size_t block : {std::size_t{1}, std::size_t{2}, std::size_t{3}, std::size_t{7}})
        {
            expect_same_as_whole_text(text, sizes(block, 4));
            if (testing::Test::HasFatalFailure())
            {
                return;
            }
        }
    }
}

// After a malformed record, CsvReader skips to the next line break. If the chunk reader instead
// carried on as if the field went on, it would read `,"` as opening a quote, see the next record's
// quote as closing it, and cut inside that record's multi-line field.
TEST(ChunkReader, MalformedRecordsDoNotShiftLaterCuts)
{
    const std::string after_closing_quote = "\"a\"b,\"\n\"q\nz\"\n";
    const std::string after_lone_carriage_return = "a\rb,\"\n\"q\nz\"\n";
    const std::string after_quote_in_unquoted = "a\"b,\"\n\"q\nz\"\n";
    for (const auto& text : {after_closing_quote, after_lone_carriage_return, after_quote_in_unquoted})
    {
        for (std::size_t block = 1; block <= text.size(); ++block)
        {
            expect_same_as_whole_text(text, sizes(block, 1));
            if (testing::Test::HasFatalFailure())
            {
                return;
            }
        }
    }
}

TEST(ChunkReader, ChunksCarryTheirFirstLine)
{
    const auto chunks = read_chunks("h\n\"a\nb\"\nc\n\nd\n", sizes(1, 1));
    std::vector<std::uint64_t> lines;
    std::vector<std::string> texts;
    for (const auto& chunk : chunks)
    {
        lines.push_back(chunk.first_line);
        texts.push_back(chunk.text);
    }
    EXPECT_EQ(texts, (std::vector<std::string>{"h\n", "\"a\nb\"\n", "c\n", "\n", "d\n"}));
    EXPECT_EQ(lines, (std::vector<std::uint64_t>{1, 2, 4, 5, 6}));
}

TEST(ChunkReader, ChunksGrowToTheTargetSize)
{
    std::string text;
    for (int i = 0; i < 1000; ++i)
    {
        text += "1234567,abc\n"; // 12 bytes
    }
    const auto chunks = read_chunks(text, sizes(100, 1000));
    for (std::size_t i = 0; i + 1 < chunks.size(); ++i)
    {
        EXPECT_GE(chunks[i].text.size(), 1000U - 12U);
        EXPECT_LE(chunks[i].text.size(), 1000U + 100U);
    }
    EXPECT_GT(chunks.size(), 9U);
    EXPECT_LT(chunks.size(), 14U);
}

TEST(ChunkReader, RemovesAByteOrderMarkEvenAcrossTinyBlocks)
{
    for (const std::size_t block : {std::size_t{1}, std::size_t{2}, std::size_t{3}, std::size_t{64}})
    {
        const auto chunks = read_chunks("\xEF\xBB\xBF" "a,b\n1,2\n", sizes(block, 1024));
        ASSERT_EQ(chunks.size(), 1U);
        EXPECT_EQ(chunks.front().text, "a,b\n1,2\n");
    }
    const auto short_input = read_chunks("\xEF\xBB", sizes(1, 1024));
    ASSERT_EQ(short_input.size(), 1U);
    EXPECT_EQ(short_input.front().text, "\xEF\xBB") << "two bytes are not a mark";
}

TEST(ChunkReader, EmptyInputHasNoChunks)
{
    EXPECT_TRUE(read_chunks("", sizes(4, 4)).empty());
    EXPECT_TRUE(read_chunks("\xEF\xBB\xBF", sizes(4, 4)).empty());
}

TEST(ChunkReader, OtherDelimiters)
{
    ChunkOptions options = sizes(1, 1);
    options.csv.delimiter = ';';
    // With ';' as delimiter, the quote after ',' is inside an unquoted field: a malformed record
    // that ends at the line break, not a quoted field running on.
    const auto chunks = read_chunks("a;\"x\ny\";b\nc,\"d\ne\n", options);
    std::vector<std::string> texts;
    for (const auto& chunk : chunks)
    {
        texts.push_back(chunk.text);
    }
    EXPECT_EQ(texts, (std::vector<std::string>{"a;\"x\ny\";b\n", "c,\"d\n", "e\n"}));
}

TEST(ChunkReader, AnUnterminatedQuoteHitsTheMaximumChunkSize)
{
    std::string text = "a\n\"never closed\n";
    text += std::string(5000, 'x');
    std::istringstream input(text);
    ChunkReader reader(input, ChunkOptions{.block_size = 64, .target_chunk_size = 512, .max_chunk_size = 1024,
                                           .csv = {}});
    ASSERT_EQ(reader.next()->text, "a\n");
    try
    {
        (void)reader.next();
        FAIL() << "expected CsvError";
    }
    catch (const CsvError& error)
    {
        EXPECT_STREQ(error.what(), "no record boundary within 1024 bytes from line 2 (is a quoted field missing its "
                                   "closing quote?)");
    }
}

TEST(ChunkReader, AnUnterminatedQuoteBelowTheMaximumIsLeftToCsvReader)
{
    const auto chunks = read_chunks("a\n\"open\nmore", sizes(2, 2));
    ASSERT_EQ(chunks.size(), 2U);
    EXPECT_EQ(chunks.back().text, "\"open\nmore");
}

TEST(ChunkReader, RejectsSizesThatCannotWork)
{
    std::istringstream input;
    EXPECT_THROW(ChunkReader(input, sizes(0, 1)), std::invalid_argument);
    EXPECT_THROW(ChunkReader(input, sizes(1, 0)), std::invalid_argument);
    EXPECT_THROW(ChunkReader(input, ChunkOptions{.block_size = 1, .target_chunk_size = 10, .max_chunk_size = 9,
                                                 .csv = {}}),
                 std::invalid_argument);
    ChunkOptions bad_delimiter = sizes(1, 1);
    bad_delimiter.csv.delimiter = '"';
    EXPECT_THROW(ChunkReader(input, bad_delimiter), std::invalid_argument);
}

// A stream whose device fails on the first read.
class FailingBuffer : public std::streambuf
{
protected:
    int_type underflow() override { throw std::ios_base::failure("device error"); }
};

TEST(ChunkReader, AStreamErrorStopsReading)
{
    FailingBuffer buffer;
    std::istream input(&buffer);
    ChunkReader reader(input, sizes(4, 4));
    EXPECT_THROW((void)reader.next(), std::runtime_error);
}

} // namespace
} // namespace dataflow
