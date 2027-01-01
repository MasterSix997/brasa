#include <brasa_core/inline_vector.hpp>
#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/type/relocatable.hpp>
#include <brasa_core/vector.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <type_traits>

using namespace brasa;

namespace {
    static_assert(!std::is_copy_constructible_v<InlineVector<int, 4>>);
    static_assert(sizeof(InlineVector<std::uint64_t, 4>) == 4 * 8 + 2 * 4 + sizeof(void*));
    static_assert(is_trivially_relocatable_v<InlineVector<Vector<int>, 2>>);
}

TEST(InlineVector, InlineElements_DoNotAllocate) {
    memory::CountingAllocator allocator;
    InlineVector<int, 4> vector(&allocator);
    EXPECT_EQ(vector.capacity(), 4u);
    vector.append({1, 2, 3, 4});

    EXPECT_TRUE(vector.is_inline());
    EXPECT_EQ(allocator.allocation_count(), 0u);

    vector.push_back(5);
    EXPECT_FALSE(vector.is_inline());
    EXPECT_EQ(allocator.allocation_count(), 1u);
    EXPECT_EQ(vector.capacity(), 8u);
    EXPECT_EQ(vector[0], 1);
    EXPECT_EQ(vector[4], 5);
}

TEST(InlineVector, Removal_KeepsTheHeapBlock) {
    memory::CountingAllocator allocator;
    InlineVector<int, 4> vector(&allocator);
    vector.resize(6, 7);

    vector.resize(2);
    EXPECT_FALSE(vector.is_inline());

    vector.shrink_to_fit();
    EXPECT_TRUE(vector.is_inline());
    EXPECT_EQ(allocator.live_allocations(), 0u);
    EXPECT_EQ(vector.size(), 2u);
    EXPECT_EQ(vector[1], 7);
}

TEST(InlineVector, ShrinkAboveInlineCapacity_ReducesTheBlock) {
    memory::CountingAllocator allocator;
    InlineVector<int, 2> vector(&allocator);
    vector.append({1, 2, 3});
    vector.reserve(50);

    vector.shrink_to_fit();

    EXPECT_EQ(vector.capacity(), 3u);
    EXPECT_EQ(allocator.live_bytes(), 3 * sizeof(int));
    EXPECT_EQ(vector[2], 3);
}

TEST(InlineVector, Reset_ReturnsToInline) {
    memory::CountingAllocator allocator;
    InlineVector<int, 2> vector(&allocator);
    ASSERT_TRUE(vector.try_reserve(2));
    EXPECT_TRUE(vector.is_inline());
    ASSERT_TRUE(vector.try_reserve(9));
    EXPECT_EQ(vector.capacity(), 9u);

    vector.reset();

    EXPECT_TRUE(vector.is_inline());
    EXPECT_EQ(allocator.live_allocations(), 0u);
    vector.push_back(1);
    EXPECT_EQ(vector[0], 1);
}

TEST(InlineVector, InsideVector_SurvivesGrowth) {
    Vector<InlineVector<int, 2>> outer;
    for (int index = 0; index < 50; ++index) {
        auto& inner = outer.emplace_back();
        for (int value = 0; value <= index % 4; ++value)
            inner.push_back(index);
    }

    const Vector<InlineVector<int, 2>> copied = outer.copy();
    outer.reset();
    for (int index = 0; index < 50; ++index) {
        const auto& inner = copied[static_cast<std::uint32_t>(index)];
        ASSERT_EQ(inner.size(), static_cast<std::uint32_t>(index % 4 + 1));
        EXPECT_EQ(inner.back(), index);
    }
}

TEST(InlineVector, ZeroedBytes_AreEmpty) {
    alignas(InlineVector<int, 3>) unsigned char bytes[sizeof(InlineVector<int, 3>)];
    std::memset(bytes, 0, sizeof(bytes));
    auto& vector = *reinterpret_cast<InlineVector<int, 3>*>(bytes);

    EXPECT_TRUE(vector.empty());
    vector.append({1, 2, 3, 4});
    EXPECT_EQ(vector[3], 4);
    vector.reset();
}
