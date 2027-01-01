#include <brasa_core/fixed_vector.hpp>
#include <brasa_core/inline_vector.hpp>
#include <brasa_core/span.hpp>
#include <brasa_core/type/relocatable.hpp>
#include <brasa_core/vector.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <stdexcept> // IWYU pragma: keep
#include <utility>
#include <vector>

using namespace brasa;

namespace {
    // Counts the live objects. A moved-from object has the value -1.
    struct Tracked {
        Tracked() noexcept { ++live; }

        Tracked(int number) noexcept
            : value(number) {
            ++live;
        }

        Tracked(const Tracked& other) noexcept(false)
            : value(other.value) {
#if defined(__cpp_exceptions)
            if (copies_until_throw >= 0 && copies_until_throw-- == 0)
                throw std::runtime_error("copy");
#endif
            ++live;
        }

        Tracked(Tracked&& other) noexcept
            : value(std::exchange(other.value, -1)) {
            ++live;
        }

        Tracked& operator=(const Tracked&) = default;
        Tracked& operator=(Tracked&&) = default;

        ~Tracked() { --live; }

        friend bool operator==(const Tracked& left, const Tracked& right) noexcept { return left.value == right.value; }

        int value = 0;
        static inline int live = 0;
        static inline int copies_until_throw = -1;
    };
}

BRASA_TRIVIALLY_RELOCATABLE(Tracked);

namespace {
    template<typename Container>
    std::vector<int> values_of(const Container& container) {
        std::vector<int> values;
        for (const Tracked& element: container)
            values.push_back(element.value);

        return values;
    }

    using Values = std::vector<int>;

    template<typename Container>
    class VectorFamily : public testing::Test {
    protected:
        void SetUp() override { ASSERT_EQ(Tracked::live, 0); }

        void TearDown() override {
            Tracked::copies_until_throw = -1;
            EXPECT_EQ(Tracked::live, 0);
        }

        static Container make(std::uint32_t count) {
            Container container;
            for (std::uint32_t index = 0; index < count; ++index)
                container.emplace_back(static_cast<int>(index));

            return container;
        }
    };

    // The inline sizes make the tests cross from the inline storage to the heap.
    using Containers = testing::Types<Vector<Tracked>, InlineVector<Tracked, 1>, InlineVector<Tracked, 5>, FixedVector<Tracked, 64>>;
    TYPED_TEST_SUITE(VectorFamily, Containers);
}

TYPED_TEST(VectorFamily, Empty_HasNoElements) {
    const TypeParam container;

    EXPECT_TRUE(container.empty());
    EXPECT_EQ(container.size(), 0u);
    EXPECT_EQ(container.begin(), container.end());
}

TYPED_TEST(VectorFamily, PushBack_KeepsOrderWhileGrowing) {
    TypeParam container;
    const Tracked copied(1000);
    for (int index = 0; index < 40; ++index)
        container.push_back(Tracked(index));

    EXPECT_EQ(container.push_back(copied).value, 1000);
    EXPECT_EQ(container.emplace_back(7).value, 7);
    ASSERT_EQ(container.size(), 42u);
    for (int index = 0; index < 40; ++index)
        EXPECT_EQ(container[static_cast<std::uint32_t>(index)].value, index);

    EXPECT_EQ(container.front().value, 0);
    EXPECT_EQ(container.back().value, 7);
}

TYPED_TEST(VectorFamily, OwnElement_CanBeInserted) {
    for (std::uint32_t count = 1; count < 12; ++count) {
        TypeParam pushed = TestFixture::make(count);
        pushed.push_back(pushed[count - 1]);
        EXPECT_EQ(pushed.back().value, static_cast<int>(count) - 1);

        TypeParam emplaced = TestFixture::make(count);
        emplaced.emplace_back(emplaced[0]);
        EXPECT_EQ(emplaced.back().value, 0);

        TypeParam moved = TestFixture::make(count);
        moved.push_back(std::move(moved[0]));
        EXPECT_EQ(moved.back().value, 0);
        EXPECT_EQ(moved.front().value, -1);

        TypeParam inserted = TestFixture::make(count);
        inserted.insert(0, inserted[count - 1]);
        EXPECT_EQ(inserted.front().value, static_cast<int>(count) - 1);
        EXPECT_EQ(inserted.back().value, static_cast<int>(count) - 1);

        TypeParam appended = TestFixture::make(count);
        appended.append(appended);
        ASSERT_EQ(appended.size(), 2 * count);
        EXPECT_EQ(appended[count].value, 0);
        EXPECT_EQ(appended.back().value, static_cast<int>(count) - 1);

        TypeParam resized = TestFixture::make(count);
        resized.resize(count + 9, resized[count - 1]);
        EXPECT_EQ(resized.back().value, static_cast<int>(count) - 1);
    }
}

TEST(VectorPushBack, OwnSmallElement_IsCopiedBeforeGrowing) {
    Vector<int> values;
    InlineVector<int, 2> inline_values;
    values.push_back(1);
    inline_values.push_back(1);
    for (int index = 0; index < 40; ++index) {
        values.push_back(values.front());
        values.push_back(static_cast<int&&>(values.front()));
        inline_values.push_back(inline_values.front());
        inline_values.push_back(static_cast<int&&>(inline_values.front()));
    }

    ASSERT_EQ(values.size(), 81u);
    ASSERT_EQ(inline_values.size(), 81u);
    EXPECT_TRUE(std::ranges::all_of(values, [](int value) { return value == 1; }));
    EXPECT_TRUE(std::ranges::all_of(inline_values, [](int value) { return value == 1; }));
}

TYPED_TEST(VectorFamily, Insert_AcceptsEveryPosition) {
    for (std::uint32_t index = 0; index <= 6; ++index) {
        TypeParam one = TestFixture::make(6);
        Values expected{0, 1, 2, 3, 4, 5};
        EXPECT_EQ(one.insert(index, Tracked(100)).value, 100);
        expected.insert(expected.begin() + index, 100);
        EXPECT_EQ(values_of(one), expected);

        TypeParam several = TestFixture::make(6);
        const Tracked added[] = {200, 201, 202};
        several.insert(index, added);
        expected = {0, 1, 2, 3, 4, 5};
        expected.insert(expected.begin() + index, {200, 201, 202});
        EXPECT_EQ(values_of(several), expected);
    }
}

TYPED_TEST(VectorFamily, Append_AcceptsAnyContiguousRange) {
    TypeParam container;
    container.append({1, 2});
    container.append(std::vector<Tracked>{3, 4});
    container.append(Span<const Tracked>());
    container.append(TestFixture::make(2));

    EXPECT_EQ(values_of(container), (Values{1, 2, 3, 4, 0, 1}));
}

TYPED_TEST(VectorFamily, Erase_KeepsOrder) {
    TypeParam container = TestFixture::make(8);

    container.erase(0);
    EXPECT_EQ(values_of(container), (Values{1, 2, 3, 4, 5, 6, 7}));
    container.erase(6);
    EXPECT_EQ(values_of(container), (Values{1, 2, 3, 4, 5, 6}));
    container.erase(1, 3);
    EXPECT_EQ(values_of(container), (Values{1, 5, 6}));
    container.erase(3, 0);
    container.erase(0, 3);
    EXPECT_TRUE(container.empty());
}

TYPED_TEST(VectorFamily, EraseSwap_MovesTheLastElement) {
    TypeParam container = TestFixture::make(4);

    container.erase_swap(0);
    EXPECT_EQ(values_of(container), (Values{3, 1, 2}));
    container.erase_swap(2);
    EXPECT_EQ(values_of(container), (Values{3, 1}));
}

TYPED_TEST(VectorFamily, EraseValue_RemovesTheFirstMatch) {
    TypeParam container;
    container.append({5, 6, 5});

    EXPECT_TRUE(container.erase_value(container[2]));
    EXPECT_EQ(values_of(container), (Values{6, 5}));
    EXPECT_FALSE(container.erase_value(9));
}

TYPED_TEST(VectorFamily, EraseIf_RemovesEveryMatch) {
    TypeParam container = TestFixture::make(10);

    EXPECT_EQ(container.erase_if([](const Tracked& element) { return element.value % 3 == 0; }), 4u);
    EXPECT_EQ(values_of(container), (Values{1, 2, 4, 5, 7, 8}));
    EXPECT_EQ(container.erase_if([](const Tracked&) { return false; }), 0u);
    EXPECT_EQ(container.erase_if([](const Tracked&) { return true; }), 6u);
    EXPECT_TRUE(container.empty());
}

TYPED_TEST(VectorFamily, Resize_AddsAndRemovesAtTheEnd) {
    TypeParam container = TestFixture::make(3);

    container.resize(5);
    EXPECT_EQ(values_of(container), (Values{0, 1, 2, 0, 0}));
    container.resize(9, Tracked(4));
    EXPECT_EQ(values_of(container), (Values{0, 1, 2, 0, 0, 4, 4, 4, 4}));
    container.resize(2);
    EXPECT_EQ(values_of(container), (Values{0, 1}));
    container.pop_back();
    container.clear();
    EXPECT_TRUE(container.empty());
}

TYPED_TEST(VectorFamily, Move_LeavesTheSourceEmptyAndUsable) {
    for (const std::uint32_t count: {1u, 8u}) {
        TypeParam source = TestFixture::make(count);
        TypeParam target = std::move(source);
        // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): the state after the move is what is tested.
        EXPECT_TRUE(source.empty());
        EXPECT_EQ(target.size(), count);

        // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move): a moved-from vector accepts new elements.
        source.push_back(9);
        target = std::move(source);
        EXPECT_EQ(values_of(target), (Values{9}));

        auto& alias = target;
        target = std::move(alias);
        EXPECT_EQ(values_of(target), (Values{9}));
    }
}

TYPED_TEST(VectorFamily, Copy_IsIndependent) {
    TypeParam source = TestFixture::make(7);
    TypeParam copied = source.copy();

    copied[0].value = 50;
    source.clear();

    EXPECT_EQ(values_of(copied), (Values{50, 1, 2, 3, 4, 5, 6}));
}

TYPED_TEST(VectorFamily, Range_ConvertsToSpan) {
    TypeParam container = TestFixture::make(3);
    const Span<Tracked> span = container;
    const Span<const Tracked> constant = std::as_const(container);

    span[1].value = 10;

    EXPECT_EQ(constant.size(), 3u);
    EXPECT_EQ(constant[1].value, 10);
    EXPECT_EQ(container.span().data(), container.data());
}

#if defined(__cpp_exceptions)
TYPED_TEST(VectorFamily, ThrowingCopy_ChangesNothing) {
    const Tracked added[] = {200, 201, 202};
    TypeParam container = TestFixture::make(6);
    const auto expect_unchanged = [&container] { EXPECT_EQ(values_of(container), (Values{0, 1, 2, 3, 4, 5})); };

    Tracked::copies_until_throw = 0;
    EXPECT_THROW(container.push_back(added[0]), std::runtime_error);
    expect_unchanged();

    Tracked::copies_until_throw = 0;
    EXPECT_THROW(container.insert(2, added[0]), std::runtime_error);
    expect_unchanged();

    Tracked::copies_until_throw = 2;
    EXPECT_THROW(container.insert(2, added), std::runtime_error);
    expect_unchanged();

    Tracked::copies_until_throw = 1;
    EXPECT_THROW(container.append(added), std::runtime_error);
    expect_unchanged();

    Tracked::copies_until_throw = 2;
    EXPECT_THROW(container.resize(12, added[0]), std::runtime_error);
    expect_unchanged();
}
#endif

#if !defined(NDEBUG)
TYPED_TEST(VectorFamily, InvalidUseDeathTest) {
    TypeParam container;

    EXPECT_DEATH((void)container[0], "vector index out of range");
    EXPECT_DEATH((void)container.front(), "vector is empty");
    EXPECT_DEATH((void)container.back(), "vector is empty");
    EXPECT_DEATH(container.pop_back(), "vector is empty");
    EXPECT_DEATH(container.erase(0), "vector index out of range");
    EXPECT_DEATH(container.erase_swap(0), "vector index out of range");
    EXPECT_DEATH(container.insert(1, Tracked(1)), "vector index out of range");
}
#endif
