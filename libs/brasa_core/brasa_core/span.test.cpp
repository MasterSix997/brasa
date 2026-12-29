#include <brasa_core/span.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

using namespace brasa;

namespace {
    struct Base {
        int value = 0;
    };

    struct Derived : Base {
        int other = 0;
    };

    static_assert(std::is_trivially_copyable_v<Span<int>>);
    static_assert(std::is_convertible_v<Span<int>, Span<const int>>);
    static_assert(!std::is_convertible_v<Span<const int>, Span<int>>);
    static_assert(std::is_convertible_v<std::vector<int>&, Span<int>>);
    static_assert(!std::is_convertible_v<const std::vector<int>&, Span<int>>);
    static_assert(std::is_convertible_v<std::vector<int>, Span<const int>>);
    static_assert(!std::is_convertible_v<std::vector<int>, Span<int>>, "a temporary container would leave the span dangling");
    static_assert(std::is_convertible_v<std::span<int>, Span<int>>);
    static_assert(!std::is_convertible_v<std::vector<Derived>&, Span<Base>>, "the elements have another size");
    static_assert(!std::is_convertible_v<std::vector<int>&, Span<const long long>>);

    constexpr int sum(Span<const int> values) {
        int total = 0;
        for (const int value: values)
            total += value;

        return total;
    }

    constexpr int NUMBERS[] = {1, 2, 3, 4};
    static_assert(sum(NUMBERS) == 10);
    static_assert(sum(Span<const int>(NUMBERS).subspan(1, 2)) == 5);
}

TEST(Span, Empty_HasNoElements) {
    const Span<int> span;

    EXPECT_TRUE(span.empty());
    EXPECT_EQ(span.data(), nullptr);
    EXPECT_EQ(span.begin(), span.end());
    EXPECT_TRUE(span.subspan(0).empty());
}

TEST(Span, Containers_AreAcceptedAsArguments) {
    std::vector<int> vector{1, 2};
    std::array<int, 3> array{1, 2, 3};
    int native[] = {4, 5};
    const std::span<int> standard(native);

    EXPECT_EQ(sum(vector), 3);
    EXPECT_EQ(sum(array), 6);
    EXPECT_EQ(sum(native), 9);
    EXPECT_EQ(sum(standard), 9);
    EXPECT_EQ(sum({7, 8}), 15);
    EXPECT_EQ(sum({}), 0);
    EXPECT_EQ(sum(std::vector<int>{5}), 5);
}

TEST(Span, Elements_CanBeWritten) {
    std::vector<int> values{1, 2, 3};
    const Span<int> span = values;

    span[1] = 20;
    span.front() = 10;
    span.back() = 30;

    EXPECT_EQ(values, (std::vector<int>{10, 20, 30}));
}

TEST(Span, Parts_KeepOrderAndBounds) {
    const Span<const int> span = NUMBERS;

    EXPECT_EQ(span.first(2).back(), 2);
    EXPECT_EQ(span.last(3).front(), 2);
    EXPECT_EQ(span.subspan(1, 2).size(), 2u);
    EXPECT_EQ(span.subspan(3)[0], 4);
    EXPECT_TRUE(span.subspan(4).empty());
    EXPECT_TRUE(span.last(0).empty());
}

#if !defined(NDEBUG)
TEST(SpanDeathTest, AccessOutsideBounds_IsRejected) {
    const Span<const int> span = NUMBERS;
    const Span<const int> empty;

    EXPECT_DEATH((void)span[4], "span index out of range");
    EXPECT_DEATH((void)empty.front(), "span is empty");
    EXPECT_DEATH((void)empty.back(), "span is empty");
    EXPECT_DEATH((void)span.first(5), "span has fewer elements");
    EXPECT_DEATH((void)span.last(5), "span has fewer elements");
    EXPECT_DEATH((void)span.subspan(5), "span has fewer elements");
    EXPECT_DEATH((void)span.subspan(2, UINT32_MAX), "span has fewer elements");
}
#endif
