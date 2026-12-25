#include <dataflow/io/csv.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace dataflow
{
namespace
{

using Rows = std::vector<std::vector<std::string>>;

// Reads every record of `text`, failing the test on the first error.
Rows read_all(std::string_view text, CsvOptions options = {})
{
    CsvReader reader(text, options);
    CsvRow row;
    Rows rows;
    for (;;)
    {
        const auto result = reader.next(row);
        if (!result)
        {
            ADD_FAILURE() << "line " << result.error().line << ", column " << result.error().column << ": "
                          << result.error().message;
            return rows;
        }
        if (!result.value())
        {
            return rows;
        }
        auto& fields = rows.emplace_back();
        for (std::size_t i = 0; i < row.size(); ++i)
        {
            fields.push_back(row[i].text);
        }
    }
}

// The first error in `text`.
Error first_error(std::string_view text)
{
    CsvReader reader(text);
    CsvRow row;
    for (;;)
    {
        auto result = reader.next(row);
        if (!result)
        {
            return result.error();
        }
        if (!result.value())
        {
            ADD_FAILURE() << "expected an error in: " << text;
            return {};
        }
    }
}

TEST(CsvReader, ReadsSimpleRecords)
{
    EXPECT_EQ(read_all("a,b,c\n1,2,3\n"), (Rows{{"a", "b", "c"}, {"1", "2", "3"}}));
}

TEST(CsvReader, AcceptsLfCrLfMixedAndAMissingFinalLineBreak)
{
    EXPECT_EQ(read_all("a,b\r\n1,2\n3,4"), (Rows{{"a", "b"}, {"1", "2"}, {"3", "4"}}));
}

TEST(CsvReader, EmptyFieldsAnywhereIncludingTheEnd)
{
    EXPECT_EQ(read_all(",a,,b,\n"), (Rows{{"", "a", "", "b", ""}}));
    EXPECT_EQ(read_all("a,"), (Rows{{"a", ""}}));
}

TEST(CsvReader, QuotedFieldsHoldDelimitersQuotesAndLineBreaks)
{
    EXPECT_EQ(read_all("\"a,b\",c\n"), (Rows{{"a,b", "c"}}));
    EXPECT_EQ(read_all("\"say \"\"hi\"\"\"\n"), (Rows{{"say \"hi\""}}));
    EXPECT_EQ(read_all("\"line 1\nline 2\",x\n"), (Rows{{"line 1\nline 2", "x"}}));
    EXPECT_EQ(read_all("\"keeps\r\ncrlf\"\n"), (Rows{{"keeps\r\ncrlf"}}));
    EXPECT_EQ(read_all("\"\"\"\"\n"), (Rows{{"\""}}));
    EXPECT_EQ(read_all("\"a\",\"\""), (Rows{{"a", ""}}));
    EXPECT_EQ(read_all("\"a\","), (Rows{{"a", ""}}));
}

TEST(CsvReader, MarksQuotedFields)
{
    CsvReader reader("\"\",x\n");
    CsvRow row;
    ASSERT_TRUE(reader.next(row).value());
    EXPECT_TRUE(row[0].quoted);
    EXPECT_FALSE(row[1].quoted);
}

TEST(CsvReader, NeverTrimsSpaces)
{
    EXPECT_EQ(read_all(" a , b \n"), (Rows{{" a ", " b "}}));
}

TEST(CsvReader, SkipsBlankLines)
{
    EXPECT_EQ(read_all("\n\r\na\n\n\nb\n\n"), (Rows{{"a"}, {"b"}}));
    EXPECT_EQ(read_all(""), Rows{});
    EXPECT_EQ(read_all("\n\n"), Rows{});
}

TEST(CsvReader, OtherDelimiters)
{
    EXPECT_EQ(read_all("a;b,c\n", {.delimiter = ';'}), (Rows{{"a", "b,c"}}));
    EXPECT_EQ(read_all("a\tb\n", {.delimiter = '\t'}), (Rows{{"a", "b"}}));
}

TEST(CsvReader, RejectsDelimitersThatCannotWork)
{
    for (const char delimiter : {'"', '\r', '\n'})
    {
        EXPECT_THROW(CsvReader("", {.delimiter = delimiter}), std::invalid_argument);
    }
}

TEST(CsvReader, RecordsKnowTheLineTheyStartOn)
{
    CsvReader reader("a\n\"two\nlines\"\n\nlast\n", {}, 10);
    CsvRow row;
    std::vector<std::uint64_t> lines;
    while (reader.next(row).value())
    {
        lines.push_back(row.line());
    }
    EXPECT_EQ(lines, (std::vector<std::uint64_t>{10, 11, 14}));
}

TEST(CsvReader, RowIndexPastTheRecordThrows)
{
    CsvReader reader("a,b,c\nx\n");
    CsvRow row;
    ASSERT_TRUE(reader.next(row).value());
    ASSERT_TRUE(reader.next(row).value());
    EXPECT_EQ(row.size(), 1U);
    EXPECT_THROW((void)row[1], std::out_of_range) << "fields of the longer previous record must not show";
}

TEST(CsvReader, QuoteInsideAnUnquotedField)
{
    EXPECT_EQ(first_error("ok\nab\"c\n"),
              (Error{.message = "quote inside an unquoted field (quote the whole field and double the quote)",
                     .line = 2,
                     .column = 3}));
}

TEST(CsvReader, TextAfterAClosingQuote)
{
    EXPECT_EQ(first_error("x,\"ab\"c\n"),
              (Error{.message = "expected a delimiter or the end of the line after a closing quote",
                     .line = 1,
                     .column = 7}));
}

TEST(CsvReader, UnterminatedQuoteIsReportedWhereItStarted)
{
    EXPECT_EQ(first_error("a\nb,\"never\nclosed\n"),
              (Error{.message = "unterminated quoted field", .line = 2, .column = 3}));
}

TEST(CsvReader, CarriageReturnWithoutLineFeed)
{
    EXPECT_EQ(first_error("a\rb\n"), (Error{.message = "carriage return without a line feed", .line = 1, .column = 2}));
    EXPECT_EQ(first_error("a\r"), (Error{.message = "carriage return without a line feed", .line = 1, .column = 2}));
}

TEST(CsvReader, ResumesAtTheNextLineAfterAnError)
{
    CsvReader reader("1,2\nb\"ad,x\n3,4\n");
    CsvRow row;
    ASSERT_TRUE(reader.next(row).value());
    const auto bad = reader.next(row);
    ASSERT_FALSE(bad.has_value());
    EXPECT_EQ(bad.error().line, 2U);
    ASSERT_TRUE(reader.next(row).value());
    EXPECT_EQ(row.line(), 3U);
    EXPECT_EQ(row[0].text, "3");
    EXPECT_FALSE(reader.next(row).value());
}

TEST(CsvReader, NothingIsLeftAfterAnUnterminatedQuote)
{
    CsvReader reader("\"open\na,b\n");
    CsvRow row;
    EXPECT_FALSE(reader.next(row).has_value());
    EXPECT_FALSE(reader.next(row).value());
}

// Random inputs built from the characters that matter to the parser. Every call must either
// read a record, report an error, or end, and the reader must reach the end in a bounded number
// of calls: no crash, no endless loop, no read past the text (AddressSanitizer checks the last in
// CI, #18). Fixed seed, so a failure is reproducible.
TEST(CsvReader, SurvivesRandomInput)
{
    constexpr std::string_view alphabet = "ab,\"\n\r ;";
    std::mt19937 random(20261225);
    std::uniform_int_distribution<std::size_t> pick(0, alphabet.size() - 1);
    std::uniform_int_distribution<std::size_t> length(0, 40);

    for (int iteration = 0; iteration < 20000; ++iteration)
    {
        std::string text(length(random), ' ');
        for (auto& c : text)
        {
            c = alphabet[pick(random)];
        }

        CsvReader reader(text);
        CsvRow row;
        std::size_t calls = 0;
        for (;;)
        {
            ASSERT_LE(++calls, text.size() + 2) << "no progress on: " << testing::PrintToString(text);
            const auto result = reader.next(row);
            if (result && !result.value())
            {
                break;
            }
        }
    }
}

TEST(StripUtf8Bom, RemovesOnlyALeadingMark)
{
    EXPECT_EQ(strip_utf8_bom("\xEF\xBB\xBF" "a,b"), "a,b");
    EXPECT_EQ(strip_utf8_bom("a,b"), "a,b");
    EXPECT_EQ(strip_utf8_bom("a\xEF\xBB\xBF"), "a\xEF\xBB\xBF");
    EXPECT_EQ(strip_utf8_bom("\xEF\xBB"), "\xEF\xBB");
}

TEST(ReadCsvHeader, BuildsTheSchema)
{
    CsvReader reader("\n\"id\",name,\"latency, ms\"\n1,a,2\n");
    const Schema schema = read_csv_header(reader);
    EXPECT_EQ(schema, Schema::from_names({"id", "name", "latency, ms"}));

    CsvRow row;
    ASSERT_TRUE(reader.next(row).value()) << "the reader continues after the header";
    EXPECT_EQ(row.line(), 3U);
}

TEST(ReadCsvHeader, EmptyInputIsAnError)
{
    CsvReader reader("\n\n");
    EXPECT_THROW((void)read_csv_header(reader), CsvError);
}

TEST(ReadCsvHeader, MalformedHeaderSaysWhere)
{
    CsvReader reader("a,b\"c\n");
    try
    {
        (void)read_csv_header(reader);
        FAIL() << "expected CsvError";
    }
    catch (const CsvError& error)
    {
        EXPECT_STREQ(error.what(), "malformed header at line 1, column 4: quote inside an unquoted field (quote "
                                   "the whole field and double the quote)");
    }
}

TEST(ReadCsvHeader, DuplicateNamesAreASchemaError)
{
    CsvReader reader("a,b,a\n");
    EXPECT_THROW((void)read_csv_header(reader), SchemaError);
}

Result<Record> parse_record(std::string_view line, const Schema& schema)
{
    CsvReader reader(line);
    CsvRow row;
    EXPECT_TRUE(reader.next(row).value());
    return to_record(row, schema);
}

TEST(ToRecord, InfersEachField)
{
    const auto schema = Schema::from_names({"a", "b", "c", "d"});
    const auto record = parse_record("42,\"007\",,true\n", schema);
    ASSERT_TRUE(record.has_value());
    EXPECT_EQ(record.value().values,
              (std::vector<Value>{Value::integer(42), Value::string("007"), Value::null(), Value::boolean(true)}));
    EXPECT_EQ(record.value().line, 1U);
}

TEST(ToRecord, QuotedEmptyIsAnEmptyStringUnquotedEmptyIsNull)
{
    const auto schema = Schema::from_names({"quoted", "unquoted"});
    EXPECT_EQ(parse_record("\"\",\n", schema).value().values, (std::vector<Value>{Value::string(""), Value::null()}));
}

TEST(ToRecord, QuotedEmptyIsNullForNonStringForcedTypes)
{
    const Schema schema({Column{.name = "n", .type = ValueType::Int}, Column{.name = "s", .type = ValueType::String}});
    EXPECT_EQ(parse_record("\"\",\"\"\n", schema).value().values,
              (std::vector<Value>{Value::null(), Value::string("")}));
}

TEST(ToRecord, QuotingDoesNotStopInference)
{
    const auto schema = Schema::from_names({"n"});
    EXPECT_EQ(parse_record("\"42\"\n", schema).value().values, std::vector<Value>{Value::integer(42)});
}

TEST(ToRecord, FieldCountMustMatchTheHeader)
{
    const auto schema = Schema::from_names({"a", "b", "c"});
    EXPECT_EQ(parse_record("1,2\n", schema).error(), (Error{.message = "expected 3 fields, found 2", .line = 1, .column = 0}));
    EXPECT_EQ(parse_record("1,2,3,4\n", schema).error().message, "expected 3 fields, found 4");
}

TEST(ToRecord, ConversionErrorsNameTheField)
{
    const Schema schema({Column{.name = "id", .type = std::nullopt}, Column{.name = "latency_ms", .type = ValueType::Int}});
    EXPECT_EQ(parse_record("1,slow\n", schema).error().message,
              "field 2 ('latency_ms'): cannot convert 'slow' to int: expected a whole number");
}

} // namespace
} // namespace dataflow
