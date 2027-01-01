#include <brasa_core/algorithm.hpp>
#include <brasa_core/container/detail/sort.hpp>
#include <brasa_core/span.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/unique.hpp>
#include <brasa_core/vector.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

using namespace brasa;

namespace {
    Vector<int> vector_of(Span<const int> values) {
        Vector<int> result;
        result.append(values);
        return result;
    }

    struct Entry {
        int key = 0;
        int order = 0;
    };

    struct KeyLess {
        bool operator()(const Entry& a, const Entry& b) const { return a.key < b.key; }
        bool operator()(const Entry& a, int key) const { return a.key < key; }
        bool operator()(int key, const Entry& b) const { return key < b.key; }
    };

    template<typename Range>
    concept Sortable = requires(Range&& range) { brasa::sort(std::forward<Range>(range)); };

    static_assert(Sortable<Vector<int>&>);
    static_assert(Sortable<Span<int>>);
    static_assert(Sortable<int (&)[3]>);
    static_assert(!Sortable<const Vector<int>&>);
    static_assert(!Sortable<Span<const int>>);
    static_assert(!Sortable<Vector<int>>, "the sorted elements would be lost");

    constexpr std::array<int, 40> sorted_at_compile_time() {
        std::array<int, 40> values{};
        for (std::size_t index = 0; index < values.size(); ++index)
            values[index] = static_cast<int>(index * 17 % 40);

        brasa::sort(values);
        return values;
    }

    static_assert(brasa::is_sorted(sorted_at_compile_time()));
    static_assert(brasa::index_of(sorted_at_compile_time(), 39) == 39);

    enum class Pattern {
        Random,
        Sorted,
        Reversed,
        Equal,
        FewValues,
        OrganPipe,
        SortedWithNoise
    };

    std::vector<int> make_pattern(Pattern pattern, std::uint32_t size, std::mt19937& random) {
        std::vector<int> values(size);
        for (std::uint32_t index = 0; index < size; ++index) {
            const int position = static_cast<int>(index);
            switch (pattern) {
            case Pattern::Random: values[index] = static_cast<int>(random() % 100000); break;
            case Pattern::Sorted: values[index] = position; break;
            case Pattern::Reversed: values[index] = -position; break;
            case Pattern::Equal: values[index] = 7; break;
            case Pattern::FewValues: values[index] = static_cast<int>(random() % 4); break;
            case Pattern::OrganPipe: values[index] = index < size / 2 ? position : static_cast<int>(size) - position; break;
            case Pattern::SortedWithNoise: values[index] = random() % 20 == 0 ? static_cast<int>(random() % size) : position; break;
            }
        }

        return values;
    }

    constexpr Pattern PATTERNS[] = {Pattern::Random,
        Pattern::Sorted,
        Pattern::Reversed,
        Pattern::Equal,
        Pattern::FewValues,
        Pattern::OrganPipe,
        Pattern::SortedWithNoise};
}

TEST(AlgorithmSearch, IndexOf_ReturnsFirstMatchOrNpos) {
    const Vector<int> values = vector_of({4, 8, 8, 2});

    EXPECT_EQ(brasa::index_of(values, 8), 1u);
    EXPECT_EQ(brasa::index_of(values, 5), npos);
    EXPECT_EQ(brasa::index_of(Vector<int>(), 5), npos);
}

TEST(AlgorithmSearch, AcceptsSpansArraysAndStandardContainers) {
    const int array[] = {1, 2, 3};
    const std::vector<int> vector{1, 2, 3};

    EXPECT_EQ(brasa::index_of(array, 2), 1u);
    EXPECT_EQ(brasa::index_of(vector, 3), 2u);
    EXPECT_TRUE(brasa::contains(Span<const int>(array), 1));
    EXPECT_FALSE(brasa::contains(vector, 4));
}

TEST(AlgorithmSearch, Value_CanHaveAnotherType) {
    Vector<String> names;
    names.emplace_back("a");
    names.emplace_back("b");

    EXPECT_EQ(brasa::index_of(names, StringView("b")), 1u);
}

TEST(AlgorithmSearch, FindIf_StopsAtTheFirstMatch) {
    const Vector<int> values = vector_of({1, 3, 6, 8});
    int calls = 0;

    const std::uint32_t index = brasa::find_if(values, [&calls](int value) {
        ++calls;
        return value % 2 == 0;
    });

    EXPECT_EQ(index, 2u);
    EXPECT_EQ(calls, 3);
    EXPECT_EQ(brasa::find_if(values, [](int value) { return value > 10; }), npos);
}

TEST(AlgorithmSearch, AnyOfAndAllOf_HandleEmptySequences) {
    const Vector<int> empty;
    const Vector<int> values = vector_of({2, 4, 5});
    const auto even = [](int value) { return value % 2 == 0; };

    EXPECT_TRUE(brasa::any_of(values, even));
    EXPECT_FALSE(brasa::all_of(values, even));
    EXPECT_FALSE(brasa::any_of(empty, even));
    EXPECT_TRUE(brasa::all_of(empty, even));
}

TEST(AlgorithmBounds, DelimitTheEqualElements) {
    const Vector<int> values = vector_of({1, 3, 3, 3, 9});

    EXPECT_EQ(brasa::lower_bound(values, 3), 1u);
    EXPECT_EQ(brasa::upper_bound(values, 3), 4u);
    EXPECT_EQ(brasa::lower_bound(values, 0), 0u);
    EXPECT_EQ(brasa::lower_bound(values, 10), 5u);
    EXPECT_EQ(brasa::upper_bound(values, 9), 5u);
    EXPECT_EQ(brasa::lower_bound(Vector<int>(), 1), 0u);
}

TEST(AlgorithmBounds, MatchTheStandardLibraryForAllSizes) {
    for (std::uint32_t size = 0; size < 40; ++size) {
        std::vector<int> values(size);
        for (std::uint32_t index = 0; index < size; ++index)
            values[index] = static_cast<int>(index / 2 * 2);

        for (int value = -1; value <= static_cast<int>(size) + 1; ++value) {
            const auto lower = std::lower_bound(values.begin(), values.end(), value) - values.begin();
            const auto upper = std::upper_bound(values.begin(), values.end(), value) - values.begin();
            EXPECT_EQ(brasa::lower_bound(values, value), static_cast<std::uint32_t>(lower));
            EXPECT_EQ(brasa::upper_bound(values, value), static_cast<std::uint32_t>(upper));
            EXPECT_EQ(brasa::binary_search(values, value), std::binary_search(values.begin(), values.end(), value));
        }
    }
}

TEST(AlgorithmBounds, Order_CanCompareWithAKey) {
    const Entry entries[] = {{1, 0}, {4, 0}, {6, 0}};

    EXPECT_EQ(brasa::lower_bound(entries, 4, KeyLess{}), 1u);
    EXPECT_EQ(brasa::upper_bound(entries, 4, KeyLess{}), 2u);
    EXPECT_TRUE(brasa::binary_search(entries, 6, KeyLess{}));
    EXPECT_FALSE(brasa::binary_search(entries, 5, KeyLess{}));
}

TEST(AlgorithmSort, MatchesTheStandardLibraryForAllPatterns) {
    std::mt19937 random(1234);
    for (const Pattern pattern: PATTERNS) {
        for (const std::uint32_t size: {0u, 1u, 2u, 3u, 7u, 24u, 25u, 26u, 64u, 128u, 129u, 130u, 1000u, 5000u}) {
            std::vector<int> values = make_pattern(pattern, size, random);
            std::vector<int> expected = values;
            std::sort(expected.begin(), expected.end());

            brasa::sort(values);

            EXPECT_EQ(values, expected) << "pattern " << static_cast<int>(pattern) << ", size " << size;
        }
    }
}

TEST(AlgorithmSort, Order_CanBeReversed) {
    Vector<int> values = vector_of({3, 1, 2});

    brasa::sort(values, [](int a, int b) { return a > b; });

    EXPECT_TRUE(brasa::equal(values, vector_of({3, 2, 1})));
}

TEST(AlgorithmSort, SameInput_GivesTheSameOrderOfEqualElements) {
    std::mt19937 random(7);
    std::vector<Entry> first(500);
    for (std::size_t index = 0; index < first.size(); ++index)
        first[index] = {static_cast<int>(random() % 10), static_cast<int>(index)};

    std::vector<Entry> second = first;
    brasa::sort(first, KeyLess{});
    brasa::sort(second, KeyLess{});

    EXPECT_TRUE(brasa::is_sorted(first, KeyLess{}));
    for (std::size_t index = 0; index < first.size(); ++index)
        EXPECT_EQ(first[index].order, second[index].order);
}

TEST(AlgorithmSort, MoveOnlyElements_AreAllKept) {
    std::mt19937 random(99);
    Vector<Unique<int>> values;
    for (int value = 0; value < 300; ++value)
        values.push_back(make_unique<int>(value));

    std::shuffle(values.begin(), values.end(), random);

    brasa::sort(values, [](const Unique<int>& a, const Unique<int>& b) { return *a < *b; });

    for (std::uint32_t index = 0; index < values.size(); ++index)
        EXPECT_EQ(*values[index], static_cast<int>(index));
}

// Builds the worst input for the pivot choice while the sort runs, as in "A Killer Adversary for Quicksort" by M. D. McIlroy.
TEST(AlgorithmSort, AdversarialInput_StaysWithinTheCostLimit) {
    constexpr std::uint32_t SIZE = 20000;
    constexpr int UNDECIDED = static_cast<int>(SIZE);
    std::vector<int> ranks(SIZE, UNDECIDED);
    std::vector<std::uint32_t> items(SIZE);
    for (std::uint32_t index = 0; index < SIZE; ++index)
        items[index] = index;

    int next_rank = 0;
    std::uint32_t candidate = 0;
    std::uint64_t comparisons = 0;
    brasa::sort(items, [&](std::uint32_t a, std::uint32_t b) {
        ++comparisons;
        if (ranks[a] == UNDECIDED && ranks[b] == UNDECIDED)
            ranks[a == candidate ? a : b] = next_rank++;

        if (ranks[a] == UNDECIDED)
            candidate = a;
        else if (ranks[b] == UNDECIDED)
            candidate = b;

        return ranks[a] < ranks[b];
    });

    // A quadratic sort would need about 100 million comparisons or more.
    EXPECT_LT(comparisons, 3'000'000u);
    EXPECT_TRUE(brasa::is_sorted(items, [&](std::uint32_t a, std::uint32_t b) { return ranks[a] < ranks[b]; }));
}

TEST(AlgorithmSort, HeapSort_SortsAllPatterns) {
    std::mt19937 random(55);
    DefaultLess less;
    for (const Pattern pattern: PATTERNS) {
        for (const std::uint32_t size: {1u, 2u, 3u, 10u, 101u, 1000u}) {
            std::vector<int> values = make_pattern(pattern, size, random);
            std::vector<int> expected = values;
            std::sort(expected.begin(), expected.end());

            detail::heap_sort(values.data(), size, less);

            EXPECT_EQ(values, expected);
        }
    }
}

TEST(Algorithm, IsSorted_AcceptsEqualElements) {
    EXPECT_TRUE(brasa::is_sorted(vector_of({1, 2, 2, 3})));
    EXPECT_FALSE(brasa::is_sorted(vector_of({1, 3, 2})));
    EXPECT_TRUE(brasa::is_sorted(Vector<int>()));
}

TEST(Algorithm, Equal_ComparesSizeAndElements) {
    const int array[] = {1, 2, 3};

    EXPECT_TRUE(brasa::equal(array, vector_of({1, 2, 3})));
    EXPECT_FALSE(brasa::equal(array, vector_of({1, 2})));
    EXPECT_FALSE(brasa::equal(array, vector_of({1, 2, 4})));
    EXPECT_TRUE(brasa::equal(Vector<int>(), Span<const int>{}));
}

TEST(Algorithm, FillAndReverse_ChangeAllElements) {
    int odd[] = {1, 2, 3};
    Vector<int> even = vector_of({1, 2, 3, 4});
    Vector<int> empty;

    brasa::reverse(odd);
    brasa::reverse(even);
    brasa::reverse(empty);
    EXPECT_TRUE(brasa::equal(odd, vector_of({3, 2, 1})));
    EXPECT_TRUE(brasa::equal(even, vector_of({4, 3, 2, 1})));

    brasa::fill(even.span().first(2), 9);
    EXPECT_TRUE(brasa::equal(even, vector_of({9, 9, 2, 1})));
}

TEST(Algorithm, MinMaxAndClamp_ReturnOneOfTheArguments) {
    const int low = 1;
    const int high = 5;
    const int same = 1;
    const int above = 9;

    EXPECT_EQ(&brasa::min(high, low), &low);
    EXPECT_EQ(&brasa::max(low, high), &high);
    EXPECT_EQ(&brasa::min(low, same), &low);
    EXPECT_EQ(&brasa::max(low, same), &low);
    EXPECT_EQ(brasa::clamp(above, low, high), 5);
    EXPECT_EQ(brasa::clamp(-3, low, high), 1);
    EXPECT_EQ(brasa::clamp(3, low, high), 3);
}

#if !defined(NDEBUG)
TEST(AlgorithmDeathTest, Preconditions_AreReported) {
    std::vector<int> equal_values(100, 1);

    EXPECT_DEATH(brasa::sort(equal_values, [](int a, int b) { return a <= b; }), "sort order is not strict");
    EXPECT_DEATH((void)brasa::clamp(1, 5, 2), "clamp limits are reversed");
}
#endif
