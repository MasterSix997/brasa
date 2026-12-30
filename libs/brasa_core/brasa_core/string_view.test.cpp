#include <brasa_core/string_view.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

using namespace brasa;

namespace {
    static_assert(std::is_trivially_copyable_v<StringView>);
    static_assert(!std::is_constructible_v<StringView, std::nullptr_t>);
    static_assert(StringView("brasa").size() == 5);
    static_assert(StringView("brasa").find('s') == 3);
    static_assert(StringView("brasa").find("asa") == 2);
    static_assert(StringView("brasa").rfind('a') == 4);
    static_assert(StringView("a") < StringView("ab"));
    static_assert(StringView("brasa").substr(1, 3) == "ras");
    static_assert(StringView(std::string_view("ab")) == "ab");
    static_assert(StringView("\x7F") < StringView("\x80"));

    struct Holder {
        char text[6];
    };

    constexpr Holder HOLDER = {"brasa"};
    static_assert(StringView(HOLDER.text) == "brasa");
    static_assert(StringView(HOLDER.text).substr(1).starts_with("ra"));
    static_assert(StringView(HOLDER.text, 5).ends_with("sa"));
    static_assert(ascii_lower('Q') == 'q' && ascii_lower('[') == '[');
}

TEST(StringView, Empty_ComparesEqualToEmptyText) {
    const StringView view;

    EXPECT_TRUE(view.empty());
    EXPECT_EQ(view.data(), nullptr);
    EXPECT_TRUE(view == "");
    EXPECT_TRUE(view.starts_with(""));
    EXPECT_TRUE(view.ends_with({}));
    EXPECT_EQ(view.find('a'), npos);
    EXPECT_EQ(view.find(""), 0u);
    EXPECT_TRUE(view < StringView("a"));
}

TEST(StringView, StandardStrings_AreAccepted) {
    const std::string text("with\0null", 9);
    const StringView view = text;

    EXPECT_EQ(view.size(), 9u);
    EXPECT_TRUE(view == text);
    EXPECT_TRUE(view != "with");
}

TEST(StringView, FixedBuffer_StopsAtTerminator) {
    char buffer[16] = "abc";

    EXPECT_EQ(StringView(buffer).size(), 3u);
}

TEST(StringView, Utf8Literal_KeepsItsBytes) {
    const StringView view = u8"\u00E7";

    EXPECT_TRUE(view == "\xC3\xA7");
}

TEST(StringView, Find_LocatesEveryOccurrence) {
    const StringView view = "ababac";

    EXPECT_EQ(view.find('a', 1), 2u);
    EXPECT_EQ(view.find('c'), 5u);
    EXPECT_EQ(view.find('z'), npos);
    EXPECT_EQ(view.find('a', 100), npos);
    EXPECT_EQ(view.find("abac"), 2u);
    EXPECT_EQ(view.find("ab", 1), 2u);
    EXPECT_EQ(view.find("ab", 3), npos);
    EXPECT_EQ(view.find("ababacc"), npos);
    EXPECT_EQ(view.find("", 6), 6u);
    EXPECT_EQ(view.find("", 7), npos);
    EXPECT_EQ(view.rfind('a'), 4u);
    EXPECT_EQ(view.rfind('z'), npos);
}

TEST(StringView, Order_IsByUnsignedByte) {
    EXPECT_TRUE(StringView("\x7F") < StringView("\x80"));
    EXPECT_TRUE(StringView("b") > StringView("abc"));
    EXPECT_TRUE((StringView("abc") <=> StringView("abc")) == 0);
}

TEST(StringView, Substr_LimitsTheCount) {
    const StringView view = "brasa";

    EXPECT_TRUE(view.substr(3) == "sa");
    EXPECT_TRUE(view.substr(3, 100) == "sa");
    EXPECT_TRUE(view.substr(5).empty());
}

TEST(StringView, AsciiComparison_IgnoresOnlyAsciiCase) {
    EXPECT_TRUE(ascii_equal_ignore_case("Brasa", "bRASA"));
    EXPECT_FALSE(ascii_equal_ignore_case("Brasa", "Bras"));
    EXPECT_FALSE(ascii_equal_ignore_case("\xC3\x87", "\xC3\xA7"));
}

TEST(Utf8, EveryCodePoint_SurvivesARoundTrip) {
    for (char32_t code_point = 0; code_point <= 0x10FFFF; ++code_point) {
        char bytes[4];
        const std::uint32_t size = utf8_encode(code_point, bytes);
        if (code_point >= 0xD800 && code_point <= 0xDFFF) {
            ASSERT_EQ(size, 0u);
            continue;
        }

        const Utf8Decoded decoded = utf8_decode(StringView(bytes, size));
        ASSERT_TRUE(decoded.valid) << static_cast<std::uint32_t>(code_point);
        ASSERT_EQ(decoded.size, size);
        ASSERT_EQ(static_cast<std::uint32_t>(decoded.code_point), static_cast<std::uint32_t>(code_point));
    }
}

TEST(Utf8, CodePointAboveTheLimit_IsNotEncoded) {
    char bytes[4];

    EXPECT_EQ(utf8_encode(0x110000, bytes), 0u);
}

TEST(Utf8, InvalidText_IsReportedAndSkipped) {
    struct Case {
        StringView text;
        std::uint32_t skipped;
    };

    const Case cases[] = {
        {"\x80", 1},             // continuation byte without a start
        {"\xC0\x80", 1},         // overlong form
        {"\xE0\x80\x80", 1},     // overlong form
        {"\xED\xA0\x80", 1},     // surrogate
        {"\xF4\x90\x80\x80", 1}, // above U+10FFFF
        {"\xFF", 1},             // never appears in UTF-8
        {"\xC3", 1},             // truncated
        {"\xE2\x82", 2},         // truncated
        {"\xF0\x9F\x98", 3},     // truncated
        {"\xE2\x82z", 2},        // interrupted by another character
    };

    for (const Case& invalid: cases) {
        const Utf8Decoded decoded = utf8_decode(invalid.text);
        EXPECT_FALSE(decoded.valid);
        EXPECT_EQ(static_cast<std::uint32_t>(decoded.code_point), 0xFFFDu);
        EXPECT_EQ(decoded.size, invalid.skipped);
        EXPECT_FALSE(utf8_valid(invalid.text));
    }
}

TEST(Utf8, Count_IsInCodePoints) {
    EXPECT_EQ(utf8_count(""), 0u);
    EXPECT_EQ(utf8_count("abc"), 3u);
    EXPECT_EQ(utf8_count("a\xC3\xA7\xF0\x9F\x98\x80"), 3u);
    EXPECT_EQ(utf8_count("a\xE2\x82z"), 3u);
    EXPECT_TRUE(utf8_valid("a\xC3\xA7\xF0\x9F\x98\x80"));
    EXPECT_TRUE(utf8_valid({}));
}

#if !defined(NDEBUG)
TEST(StringViewDeathTest, InvalidUse_IsRejected) {
    const StringView view = "abc";
    const char* const missing = nullptr;

    EXPECT_DEATH((void)view[3], "string view index out of range");
    EXPECT_DEATH((void)view.substr(4), "string view offset out of range");
    EXPECT_DEATH((void)StringView(missing), "string view text is null");
    EXPECT_DEATH((void)utf8_decode({}), "no text to decode");
}
#endif
