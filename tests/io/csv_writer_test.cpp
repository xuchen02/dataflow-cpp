#include <dataflow/io/csv.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace dataflow
{
namespace
{

std::string write(const std::vector<Value>& values, CsvOptions options = {})
{
    std::string out;
    CsvWriter(options).write_record(out, values);
    return out;
}

TEST(CsvWriter, WritesPlainFieldsWithoutQuotes)
{
    EXPECT_EQ(write({Value::integer(1), Value::floating(2.5), Value::boolean(true), Value::string("a b")}),
              "1,2.5,true,a b\n");
}

TEST(CsvWriter, QuotesOnlyWhatNeedsIt)
{
    EXPECT_EQ(write({Value::string("a,b")}), "\"a,b\"\n");
    EXPECT_EQ(write({Value::string("say \"hi\"")}), "\"say \"\"hi\"\"\"\n");
    EXPECT_EQ(write({Value::string("two\nlines")}), "\"two\nlines\"\n");
    EXPECT_EQ(write({Value::string("cr\r")}), "\"cr\r\"\n");
    EXPECT_EQ(write({Value::string("a;b"), Value::string("c,d")}, {.delimiter = ';'}), "\"a;b\";c,d\n");
}

TEST(CsvWriter, NullIsEmptyAndAnEmptyStringIsQuoted)
{
    EXPECT_EQ(write({Value::null(), Value::string(""), Value::null()}), ",\"\",\n");
}

TEST(CsvWriter, CrLfLineEndings)
{
    EXPECT_EQ(write({Value::integer(1), Value::integer(2)}, {.delimiter = ',', .line_ending = LineEnding::CrLf}),
              "1,2\r\n");
}

TEST(CsvWriter, WritesTheHeader)
{
    std::string out;
    CsvWriter().write_header(out, Schema::from_names({"id", "latency, ms"}));
    EXPECT_EQ(out, "id,\"latency, ms\"\n");

    out.clear();
    CsvWriter().write_header(out, Schema::from_names({""}));
    EXPECT_EQ(out, "\"\"\n") << "a one-column header with an empty name must not be a blank line";
}

TEST(CsvWriter, RejectsDelimitersThatCannotWork)
{
    EXPECT_THROW(CsvWriter({.delimiter = '"'}), std::invalid_argument);
}

// What is written reads back as the same records, for the values that need care.
TEST(CsvWriter, RoundTripsThroughTheReader)
{
    const Schema schema({Column{.name = "text", .type = ValueType::String}, Column{.name = "n", .type = std::nullopt},
                         Column{.name = "x", .type = std::nullopt}});
    const std::vector<std::vector<Value>> records = {
        {Value::string("plain"), Value::integer(-3), Value::floating(3.0)},
        {Value::string(""), Value::null(), Value::floating(0.1)},
        {Value::string("a,\"b\"\r\nc"), Value::boolean(false), Value::null()},
        {Value::string(" spaced "), Value::integer(9223372036854775807), Value::string("007")},
    };

    for (const auto line_ending : {LineEnding::Lf, LineEnding::CrLf})
    {
        const CsvOptions options{.delimiter = ',', .line_ending = line_ending};
        const CsvWriter writer(options);
        std::string out;
        writer.write_header(out, schema);
        for (const auto& values : records)
        {
            writer.write_record(out, values);
        }

        CsvReader reader(out, options);
        EXPECT_EQ(read_csv_header(reader), Schema::from_names({"text", "n", "x"}))
            << "the header carries names, not forced types";
        CsvRow row;
        for (const auto& expected : records)
        {
            ASSERT_TRUE(reader.next(row).value());
            const auto record = to_record(row, schema);
            ASSERT_TRUE(record.has_value()) << record.error().message;
            EXPECT_EQ(record.value().values, expected);
        }
        EXPECT_FALSE(reader.next(row).value());
    }
}

// The documented limit (docs/FORMATS.md): one column, null value, blank line, skipped.
TEST(CsvWriter, ASingleColumnNullIsABlankLineThatReadingSkips)
{
    std::string out;
    const CsvWriter writer;
    writer.write_header(out, Schema::from_names({"only"}));
    writer.write_record(out, std::vector<Value>{Value::null()});
    writer.write_record(out, std::vector<Value>{Value::integer(1)});
    EXPECT_EQ(out, "only\n\n1\n");

    CsvReader reader(out);
    (void)read_csv_header(reader);
    CsvRow row;
    ASSERT_TRUE(reader.next(row).value());
    EXPECT_EQ(row[0].text, "1");
}

} // namespace
} // namespace dataflow
