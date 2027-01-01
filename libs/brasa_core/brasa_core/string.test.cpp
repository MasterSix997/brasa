#include <brasa_core/fixed_string.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/vector.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <type_traits>
#include <utility>

using namespace brasa;

namespace {
    static_assert(!std::is_copy_constructible_v<String> && !std::is_copy_assignable_v<String>);
    static_assert(std::is_nothrow_move_constructible_v<String> && std::is_nothrow_move_assignable_v<String>);
    static_assert(!std::is_convertible_v<const char*, String> && !std::is_convertible_v<StringView, String>);
    static_assert(std::is_convertible_v<const String&, StringView>);

    constinit String g_string;

    // Fails every allocation after the first `limit` ones.
    class LimitedAllocator : public memory::AllocatorImpl<LimitedAllocator> {
    public:
        explicit LimitedAllocator(int limit) noexcept
            : m_remaining(limit) {}

    private:
        friend memory::AllocatorImpl<LimitedAllocator>;

        void* do_allocate(std::size_t size, std::size_t alignment) noexcept {
            return m_remaining-- > 0 ? memory::default_allocator().try_allocate(size, alignment) : nullptr;
        }

        void* do_reallocate(void* pointer, std::size_t old_size, std::size_t new_size, std::size_t alignment) noexcept {
            return m_remaining-- > 0 ? memory::default_allocator().try_reallocate(pointer, old_size, new_size, alignment) : nullptr;
        }

        void do_deallocate(void* pointer, std::size_t size, std::size_t alignment) noexcept {
            memory::default_allocator().deallocate(pointer, size, alignment);
        }

        int m_remaining;
    };
}

TEST(String, Empty_HasTextWithoutAllocating) {
    memory::CountingAllocator allocator;
    const String string(&allocator);

    EXPECT_STREQ(string.c_str(), "");
    EXPECT_EQ(string, "");
    EXPECT_EQ(string.capacity(), 0u);
    EXPECT_EQ(allocator.allocation_count(), 0u);
    EXPECT_TRUE(g_string.empty());
}

TEST(String, AssignEmptyText_DoesNotAllocate) {
    memory::CountingAllocator allocator;
    String string("", &allocator);
    string.assign(StringView());
    string.append("");
    string.erase(0);
    string.resize(0);

    EXPECT_EQ(allocator.allocation_count(), 0u);
}

TEST(String, TextIsNullTerminated_AfterEveryChange) {
    String string("abc");
    EXPECT_STREQ(string.c_str(), "abc");
    string.append("def");
    EXPECT_STREQ(string.c_str(), "abcdef");
    string += '!';
    EXPECT_STREQ(string.c_str(), "abcdef!");
    string.insert(3, "--");
    EXPECT_STREQ(string.c_str(), "abc--def!");
    string.erase(3, 2);
    EXPECT_STREQ(string.c_str(), "abcdef!");
    string.erase(3);
    EXPECT_STREQ(string.c_str(), "abc");
    string.resize(5, 'x');
    EXPECT_STREQ(string.c_str(), "abcxx");
    string.resize(1);
    EXPECT_STREQ(string.c_str(), "a");
    string.reserve(100);
    EXPECT_STREQ(string.c_str(), "a");
    string.clear();
    EXPECT_STREQ(string.c_str(), "");
    EXPECT_GE(string.capacity(), 100u);
}

TEST(String, AppendCharacter_MatchesStdString) {
    String string;
    std::string expected;
    for (int index = 0; index < 1000; ++index) {
        const char character = static_cast<char>('a' + index % 26);
        string.append(character);
        expected.push_back(character);
        ASSERT_STREQ(string.c_str(), expected.c_str());
    }
}

TEST(String, Reserve_AvoidsLaterAllocations) {
    memory::CountingAllocator allocator;
    String string(&allocator);
    string.reserve(10);
    EXPECT_EQ(string.capacity(), 10u);

    string.append("0123456789");
    EXPECT_EQ(allocator.allocation_count(), 1u);
}

TEST(String, NullCharacters_ArePartOfTheText) {
    const String string(StringView("a\0b", 3));
    EXPECT_EQ(string.size(), 3u);
    EXPECT_EQ(string.view(), StringView("a\0b", 3));
}

TEST(String, PartOfItself_CanBeAdded) {
    // These strings have no free room, so adding text reallocates the block that holds the text being copied.
    String appended("0123456");
    appended.append(appended.view().substr(2, 3));
    EXPECT_EQ(appended, "0123456234");

    String inserted("0123456");
    inserted.insert(3, inserted.view().substr(1, 5));
    EXPECT_EQ(inserted, "012123453456");

    String whole("0123456");
    whole.insert(0, whole);
    EXPECT_EQ(whole, "01234560123456");

    String assigned("0123456");
    assigned.assign(assigned.view().substr(2));
    EXPECT_EQ(assigned, "23456");
    assigned.assign(assigned);
    EXPECT_EQ(assigned, "23456");
}

TEST(String, AppendCodePoint_EncodesUtf8) {
    String string;
    string.append_code_point(U'a').append_code_point(U'\u00E7').append_code_point(U'\U0001F525');
    EXPECT_EQ(string, StringView(u8"a\u00E7\U0001F525"));

    string.clear();
    string.append_code_point(static_cast<char32_t>(0xD800));
    EXPECT_EQ(string, StringView(u8"\uFFFD"));
}

TEST(String, CopyAndMove_FollowTheAllocator) {
    memory::CountingAllocator first;
    memory::CountingAllocator second;
    String source("text", &first);

    const String copy = source.copy();
    const String other = source.copy(&second);
    EXPECT_EQ(copy.allocator(), &first);
    EXPECT_EQ(other.allocator(), &second);
    EXPECT_EQ(copy, other);

    const char* const block = source.data();
    String target("old", &second);
    target = std::move(source);
    EXPECT_EQ(target.data(), block);
    EXPECT_EQ(target.allocator(), &first);
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): the state after the move is what is tested.
    EXPECT_TRUE(source.empty());
    // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move): a moved-from string accepts new text.
    source.append("again");
    EXPECT_EQ(source, "again");
}

TEST(String, Reset_FreesMemory) {
    memory::CountingAllocator allocator;
    String string("text", &allocator);
    string.reset();
    EXPECT_EQ(allocator.live_allocations(), 0u);
    EXPECT_STREQ(string.c_str(), "");
    string.assign("again");
    EXPECT_EQ(string.allocator(), &allocator);
}

TEST(String, FailedAllocation_KeepsTheText) {
    LimitedAllocator allocator(1);
    String string("text", &allocator);

    EXPECT_FALSE(string.try_append("a longer text"));
    EXPECT_FALSE(string.try_assign("a longer text"));
    EXPECT_FALSE(string.try_reserve(100));
    EXPECT_STREQ(string.c_str(), "text");
    EXPECT_TRUE(string.try_assign("abcd"));
}

TEST(String, Comparison_AcceptsEveryTextType) {
    const String string("abc");
    const FixedString32 fixed("abc");
    const std::string standard("abc");

    EXPECT_TRUE(string == "abc" && "abc" == string);
    EXPECT_TRUE(string == string.view() && string.view() == string);
    EXPECT_TRUE(string == fixed && fixed == string);
    EXPECT_TRUE(string == standard && standard == string);
    EXPECT_TRUE(string == String("abc") && string != String("abd"));
    EXPECT_TRUE(string < "abd" && string < String("abd") && "abb" < string && fixed <= string);
}

TEST(String, InVector_MovesAndCopies) {
    Vector<String> strings;
    for (int index = 0; index < 20; ++index)
        strings.push_back(String(std::to_string(index)));

    const Vector<String> copy = strings.copy();
    strings.erase(0);
    EXPECT_EQ(copy[0], "0");
    EXPECT_EQ(strings[18], "19");
}

TEST(StringDeathTest, OutOfMemory_IsReported) {
    LimitedAllocator allocator(0);
    String string(&allocator);
    EXPECT_DEATH(string.append("text"), "string cannot grow");
}

#ifndef NDEBUG
TEST(StringDeathTest, OffsetOutOfRange_IsReported) {
    String string("abc");
    EXPECT_DEATH(string.insert(4, "x"), "string offset out of range");
    EXPECT_DEATH(string.erase(4), "string offset out of range");
    EXPECT_DEATH(static_cast<void>(string[3]), "string index out of range");
}
#endif
