#include <brasa_core/c/name.h>
#include <brasa_core/c/string.h>
#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/name.hpp>
#include <brasa_core/string.hpp>

#include <gtest/gtest.h>

#include <type_traits>
#include <utility>

extern "C" brasa_string_t brasa_test_c_greeting(void);

using namespace brasa;

static_assert(std::is_standard_layout_v<String>);
static_assert(sizeof(String) == sizeof(brasa_string_t) && alignof(String) == alignof(brasa_string_t));

TEST(CStringInterop, StringFilledInC_BelongsToCpp) {
    brasa_string_t raw = brasa_test_c_greeting();
    const String string = std::move(String::from_raw(raw));

    EXPECT_EQ(string, "hello, world");
    EXPECT_EQ(raw.data, nullptr);
}

TEST(CStringInterop, StringFromCpp_ChangesInC) {
    memory::CountingAllocator allocator;
    String string("abc", &allocator);
    EXPECT_TRUE(brasa_string_append(&string.raw(), {.data = "def", .size = 3}));
    EXPECT_STREQ(brasa_string_c_str(&string.raw()), "abcdef");
    EXPECT_TRUE(brasa_string_reserve(&string.raw(), 50));
    EXPECT_EQ(string.capacity(), 50u);
    brasa_string_clear(&string.raw());
    EXPECT_TRUE(string.empty());
    brasa_string_reset(&string.raw());
    EXPECT_EQ(allocator.live_allocations(), 0u);
    EXPECT_STREQ(brasa_string_c_str(&string.raw()), "");
}

TEST(CNameInterop, Name_MatchesCpp) {
    EXPECT_EQ(brasa_name({.data = "Position", .size = 8}), Name("Position").hash());
    EXPECT_EQ(brasa_name({.data = nullptr, .size = 0}), 0u);
}
