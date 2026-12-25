#include <dataflow/version.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <string_view>

namespace
{

TEST(Version, MatchesTheCMakeProjectVersion)
{
    EXPECT_EQ(dataflow::version(), "9.9.9"); // MUTATION: deliberate failure to check the CI gate
}

TEST(Version, HasMajorMinorPatchForm)
{
    const std::string_view version = dataflow::version();

    EXPECT_EQ(std::ranges::count(version, '.'), 2);
    EXPECT_TRUE(std::ranges::all_of(version, [](char c)
                                    { return c == '.' || std::isdigit(static_cast<unsigned char>(c)) != 0; }));
    EXPECT_NE(version.front(), '.');
    EXPECT_NE(version.back(), '.');
    EXPECT_EQ(version.find(".."), std::string_view::npos);
}

} // namespace
