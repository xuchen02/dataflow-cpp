#include <dataflow/core/result.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>

namespace dataflow
{
namespace
{

Result<int> half(int n)
{
    if (n % 2 != 0)
    {
        return Error{.message = "odd", .line = 3, .column = 7};
    }
    return n / 2;
}

TEST(Result, HoldsAValue)
{
    const auto result = half(8);
    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(static_cast<bool>(result));
    EXPECT_EQ(result.value(), 4);
}

TEST(Result, HoldsAnErrorWithItsPosition)
{
    const auto result = half(3);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), (Error{.message = "odd", .line = 3, .column = 7}));
}

TEST(Result, ReadingTheWrongSideIsAProgrammingError)
{
    EXPECT_THROW((void)half(3).value(), BadResultAccess);
    EXPECT_THROW((void)half(8).error(), BadResultAccess);
    try
    {
        (void)half(3).value();
    }
    catch (const BadResultAccess& error)
    {
        EXPECT_STREQ(error.what(), "Result::value() called on an error: odd");
    }
}

TEST(Result, MovesMoveOnlyValuesOut)
{
    Result<std::unique_ptr<int>> result = std::make_unique<int>(5);
    const std::unique_ptr<int> owned = std::move(result).value();
    ASSERT_NE(owned, nullptr);
    EXPECT_EQ(*owned, 5);
}

TEST(Result, ValueCanBeChangedInPlace)
{
    Result<std::string> result = std::string("a");
    result.value() += "b";
    EXPECT_EQ(result.value(), "ab");
}

} // namespace
} // namespace dataflow
