#include <brasa_core/fixed_string.hpp>
#include <brasa_core/string_view.hpp>

#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <type_traits>

using namespace brasa;

namespace {
    static_assert(sizeof(FixedString<4>) == 4 && sizeof(FixedString32) == 32 && sizeof(FixedString512) == 512);
    static_assert(sizeof(FixedString<65536>) == 65536 && FixedString<65536>::capacity() == 65533);
    static_assert(std::is_trivially_copyable_v<FixedString32> && std::has_unique_object_representations_v<FixedString32>);
    static_assert(FixedString32::capacity() == 29);

    constexpr FixedString32 PLAYER = "Player";
    static_assert(PLAYER == "Player" && PLAYER.size() == 6 && PLAYER.c_str()[6] == '\0');

    consteval FixedString<8> changed_at_compile_time() {
        FixedString<8> text("abcde");
        text.assign("ab");
        text.append("c");
        return text;
    }

    static_assert(changed_at_compile_time() == "abc" && changed_at_compile_time().c_str()[4] == '\0');

    bool same_bytes(const FixedString<16>& left, const FixedString<16>& right) {
        return std::memcmp(&left, &right, sizeof(left)) == 0;
    }
}

TEST(FixedString, FullText_IsNullTerminated) {
    const FixedString<8> text("12345");
    EXPECT_EQ(text.size(), text.capacity());
    EXPECT_STREQ(text.c_str(), "12345");
}

TEST(FixedString, BytesAfterTheText_AreZero) {
    FixedString<16> text("0123456789");
    text.assign("ab");
    EXPECT_TRUE(same_bytes(text, "ab"));
    text.append("cdef");
    text.assign(text.view().substr(2, 2));
    EXPECT_TRUE(same_bytes(text, "cd"));
    text.assign_truncated("0123456789abcdef");
    text.clear();
    EXPECT_TRUE(same_bytes(text, FixedString<16>()));
}

TEST(FixedString, TooMuchText_ChangesNothing) {
    FixedString<8> text("abc");
    EXPECT_FALSE(text.try_append("def"));
    EXPECT_FALSE(text.try_assign("123456"));
    EXPECT_EQ(text, "abc");
    EXPECT_TRUE(text.try_append("de"));
    EXPECT_EQ(text, "abcde");
}

TEST(FixedString, AssignTruncated_KeepsCodePointsWhole) {
    FixedString<8> text;
    text.assign_truncated("abcdefgh");
    EXPECT_EQ(text, "abcde");
    text.assign_truncated(u8"abcd\u00E7");
    EXPECT_EQ(text, "abcd");
    text.assign_truncated(u8"abc\u00E7d");
    EXPECT_EQ(text, StringView(u8"abc\u00E7"));
    text.assign_truncated(u8"ab\U0001F525");
    EXPECT_EQ(text, "ab");

    FixedString<4> tiny;
    tiny.assign_truncated(u8"\u00E7");
    EXPECT_EQ(tiny, "");

    // Only continuation bytes, so there is no start of a code point where the text can be cut.
    text.assign_truncated("\x80\x80\x80\x80\x80\x80\x80");
    EXPECT_EQ(text.size(), 5u);
}

TEST(FixedString, PartOfItself_CanBeAppended) {
    FixedString<16> text("abc");
    text.append(text);
    EXPECT_EQ(text, "abcabc");
}

TEST(FixedStringDeathTest, TooMuchText_IsReportedInEveryBuild) {
    FixedString<8> text("abc");
    const std::string large(6, 'x');
    EXPECT_DEATH(text.append("def"), "text too large for a fixed string");
    EXPECT_DEATH(text = FixedString<8>(large), "text too large for a fixed string");
}
