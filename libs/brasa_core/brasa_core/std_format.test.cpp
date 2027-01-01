#include <brasa_core/fixed_string.hpp>
#include <brasa_core/std_format.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>

#include <gtest/gtest.h>

#include <format>
#include <string>

using namespace brasa;

TEST(StdFormat, TextTypes_FormatAsText) {
    const String string("owned");
    const FixedString<32> fixed("fixed");

    EXPECT_EQ(std::format("{} {} {}", StringView("view"), string, fixed), "view owned fixed");
}

TEST(StdFormat, FormatSpecification_IsAccepted) {
    const String string("ab");
    const FixedString<16> fixed("cd");

    EXPECT_EQ(std::format("[{:>4}] [{:*<4}] [{:.1}]", string, fixed, StringView("ef")), "[  ab] [cd**] [e]");
}

TEST(StdFormat, TextWithNullCharacter_IsFormattedWhole) {
    EXPECT_EQ(std::format("{}", StringView("a\0b", 3)), std::string("a\0b", 3));
}

TEST(StdFormat, EmptyTexts_FormatAsNothing) {
    EXPECT_EQ(std::format("[{}{}{}]", StringView(), String(), FixedString<16>()), "[]");
}

TEST(StdFormat, FormatText_ReturnsString) {
    const String name("Player");
    const String text = format_text("{} has {} of {:.1f}", name, 3, 4.25);

    EXPECT_EQ(text, std::format("Player has 3 of {:.1f}", 4.25));
}

TEST(StdFormat, FormatTextWithoutArguments_CopiesFormat) {
    EXPECT_EQ(format_text("{{plain}}"), "{plain}");
    EXPECT_TRUE(format_text("").empty());
}

TEST(StdFormat, FormatText_GrowsForLongResult) {
    const std::string chunk(5000, 'x');

    EXPECT_EQ(format_text("{}|{}", chunk, chunk), chunk + "|" + chunk);
}
