#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/memory/scratch_arena.hpp>

#include <gtest/gtest.h>

#include <cstdint>

using namespace brasa::memory;

TEST(CountingAllocator, Counts_FollowEveryBlock) {
    CountingAllocator counting;

    void* first = counting.allocate(100, 16);
    void* second = counting.reallocate(nullptr, 0, 28, 16);
    EXPECT_EQ(counting.allocation_count(), 2u);
    EXPECT_EQ(counting.live_allocations(), 2u);
    EXPECT_EQ(counting.live_bytes(), 128u);

    first = counting.reallocate(first, 100, 1000, 16);
    EXPECT_EQ(counting.allocation_count(), 2u);
    EXPECT_EQ(counting.live_bytes(), 1028u);

    counting.reset_counts();
    counting.deallocate(first, 1000, 16);
    EXPECT_EQ(counting.reallocate(second, 28, 0, 16), nullptr);
    EXPECT_EQ(counting.allocation_count(), 0u);
    EXPECT_EQ(counting.live_allocations(), 0u);
    EXPECT_EQ(counting.live_bytes(), 0u);
}

TEST(CountingAllocator, FailedAllocation_IsNotCounted) {
    ScratchArena<0> parent;
    CountingAllocator counting(&parent);

    EXPECT_EQ(counting.try_allocate(SIZE_MAX, 8), nullptr);
    EXPECT_EQ(counting.allocation_count(), 0u);
    EXPECT_EQ(counting.live_bytes(), 0u);
}

TEST(CountingAllocator, Parent_ReceivesTheCalls) {
    CountingAllocator parent;
    CountingAllocator child(&parent);

    void* block = child.allocate(64, 8);
    EXPECT_EQ(parent.live_bytes(), 64u);

    child.deallocate(block, 64, 8);
    EXPECT_EQ(parent.live_allocations(), 0u);
}
