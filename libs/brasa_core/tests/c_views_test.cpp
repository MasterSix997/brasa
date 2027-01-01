#include <brasa_core/c/span.h>
#include <brasa_core/c/string_view.h>
#include <brasa_core/span.hpp>
#include <brasa_core/string_view.hpp>

#include <gtest/gtest.h>

#include <bit>
#include <type_traits>

extern "C" int brasa_test_sum(brasa_span_t values);
extern "C" brasa_string_view_t brasa_test_text(void);
extern "C" brasa_string_view_t brasa_test_view_of(const char* text);

using namespace brasa;

static_assert(sizeof(Span<int>) == sizeof(brasa_span_t) && alignof(Span<int>) == alignof(brasa_span_t));
static_assert(sizeof(StringView) == sizeof(brasa_string_view_t) && alignof(StringView) == alignof(brasa_string_view_t));
static_assert(std::is_standard_layout_v<Span<int>> && std::is_standard_layout_v<StringView>);

TEST(CViews, Span_HasTheSameBytesInC) {
    int values[] = {1, 2, 3};

    EXPECT_EQ(brasa_test_sum(std::bit_cast<brasa_span_t>(Span<int>(values))), 6);
    EXPECT_EQ(brasa_test_sum({}), 0);
}

TEST(CViews, StringView_HasTheSameBytesInC) {
    EXPECT_TRUE(std::bit_cast<StringView>(brasa_test_text()) == "brasa");
    EXPECT_TRUE(std::bit_cast<StringView>(brasa_string_view_t{}).empty());
}

TEST(CViews, Text_RefersToTheCString) {
    const char* const text = "Player";
    const brasa_string_view_t view = brasa_test_view_of(text);

    EXPECT_EQ(view.data, text);
    EXPECT_EQ(view.size, 6u);
    EXPECT_EQ(brasa_test_view_of("").size, 0u);
    EXPECT_EQ(brasa_test_view_of(nullptr).data, nullptr);
    EXPECT_EQ(brasa_test_view_of(nullptr).size, 0u);
}
