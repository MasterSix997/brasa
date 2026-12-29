#include <brasa_core/span.hpp>
#include <brasa_core/std_interop.hpp>
#include <brasa_core/string_view.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <ranges>
#include <span>
#include <string_view>

using namespace brasa;

namespace {
    static_assert(std::ranges::contiguous_range<Span<int>> && std::ranges::view<Span<int>>);
    static_assert(std::ranges::contiguous_range<StringView> && std::ranges::view<StringView>);

    Span<int> temporary_span(int (&values)[3]) {
        return values;
    }
}

TEST(StdInterop, TemporarySpan_ConvertsToStandardSpan) {
    int values[] = {3, 1, 2};
    const std::span<int> standard = temporary_span(values);

    EXPECT_EQ(standard.data(), values);
    EXPECT_EQ(standard.size(), 3u);
}

TEST(StdInterop, RangeAlgorithms_AcceptTemporaryViews) {
    int values[] = {3, 1, 2};

    std::ranges::sort(temporary_span(values));
    const auto found = std::ranges::find(temporary_span(values), 2);

    EXPECT_EQ(found, values + 1);
}

TEST(StdInterop, StringView_ConvertsToStandardView) {
    EXPECT_EQ(to_std_string_view("brasa"), std::string_view("brasa"));
    EXPECT_TRUE(to_std_string_view({}).empty());
}
