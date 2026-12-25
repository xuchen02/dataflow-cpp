#include <dataflow/core/record.hpp>
#include <dataflow/core/schema.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace dataflow
{
namespace
{

TEST(Schema, KeepsColumnOrderAndFindsColumnsByName)
{
    const auto schema = Schema::from_names({"timestamp", "service", "latency_ms"});

    EXPECT_EQ(schema.size(), 3U);
    EXPECT_EQ(schema.column(0).name, "timestamp");
    EXPECT_EQ(schema.column(2).name, "latency_ms");
    EXPECT_EQ(schema.find("service"), 1U);
    EXPECT_EQ(schema.find("missing"), std::nullopt);
    EXPECT_EQ(schema.find("Service"), std::nullopt) << "names are case-sensitive";
}

TEST(Schema, FromNamesInfersEveryColumn)
{
    const auto schema = Schema::from_names({"a", "b"});
    for (const auto& column : schema.columns())
    {
        EXPECT_FALSE(column.type.has_value());
    }
}

TEST(Schema, KeepsForcedTypes)
{
    const Schema schema({Column{.name = "zip", .type = ValueType::String}, Column{.name = "n", .type = std::nullopt}});
    EXPECT_EQ(schema.column(0).type, ValueType::String);
    EXPECT_EQ(schema.column(1).type, std::nullopt);
}

TEST(Schema, RejectsDuplicateNamesSayingWhichColumns)
{
    try
    {
        (void)Schema::from_names({"id", "name", "id"});
        FAIL() << "expected SchemaError";
    }
    catch (const SchemaError& error)
    {
        EXPECT_STREQ(error.what(), "duplicate column name 'id' (columns 1 and 3)");
    }
}

TEST(Schema, AllowsAnEmptyNameOnce)
{
    EXPECT_EQ(Schema::from_names({"a", "", "b"}).find(""), 1U);
    EXPECT_THROW((void)Schema::from_names({"", ""}), SchemaError);
}

TEST(Schema, EmptySchemaIsValid)
{
    const auto schema = Schema::from_names({});
    EXPECT_EQ(schema.size(), 0U);
    EXPECT_EQ(schema.find("a"), std::nullopt);
}

TEST(Schema, ColumnOutOfRangeThrows)
{
    const auto schema = Schema::from_names({"a"});
    EXPECT_THROW((void)schema.column(1), std::out_of_range);
}

TEST(Chunk, ChunksShareOneImmutableSchema)
{
    const auto schema = std::make_shared<const Schema>(Schema::from_names({"id"}));
    const Chunk first{.sequence = 0, .schema = schema, .records = {Record{.values = {Value::integer(1)}, .line = 2}}};
    const Chunk second{.sequence = 1, .schema = schema, .records = {}};

    EXPECT_EQ(first.schema.get(), second.schema.get());
    EXPECT_EQ(schema.use_count(), 3);
    EXPECT_EQ(first.records.front().line, 2U);
}

} // namespace
} // namespace dataflow
