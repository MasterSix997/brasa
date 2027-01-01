#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/memory/scratch_arena.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

using namespace brasa::memory;

namespace {
    // Refuses blocks larger than `LIMIT`.
    class SmallBlockAllocator final : public AllocatorImpl<SmallBlockAllocator> {
    public:
        static constexpr std::size_t LIMIT = 512;

        static void* do_allocate(std::size_t size, std::size_t alignment) noexcept {
            return size <= LIMIT ? default_allocator().try_allocate(size, alignment) : nullptr;
        }

        static void* do_reallocate(void*, std::size_t, std::size_t, std::size_t) noexcept { return nullptr; }

        static void do_deallocate(void* pointer, std::size_t size, std::size_t alignment) noexcept {
            default_allocator().deallocate(pointer, size, alignment);
        }
    };
}

TEST(ScratchArena, InlineBuffer_AvoidsTheParent) {
    CountingAllocator parent;
    ScratchArena<256> arena(&parent);

    EXPECT_NE(arena.allocate(100, 8), nullptr);
    EXPECT_NE(arena.allocate(100, 8), nullptr);
    EXPECT_EQ(parent.allocation_count(), 0u);
}

TEST(ScratchArena, OddInlineSize_IsFullyUsable) {
    CountingAllocator parent;
    ScratchArena<101> arena(&parent);

    EXPECT_NE(arena.allocate(101, 1), nullptr);
    EXPECT_EQ(parent.allocation_count(), 0u);
}

TEST(ScratchArena, FullBuffer_GrowsThroughTheParentAndReturnsEverything) {
    CountingAllocator parent;
    {
        ScratchArena<64> arena(&parent);
        for (int index = 0; index < 1000; ++index)
            std::memset(arena.allocate(100, 8), index, 100);

        EXPECT_GT(parent.live_allocations(), 1u);
        EXPECT_LT(parent.allocation_count(), 12u);
    }

    EXPECT_EQ(parent.live_allocations(), 0u);
    EXPECT_EQ(parent.live_bytes(), 0u);
}

TEST(ScratchArena, Blocks_AreAlignedAndDistinct) {
    ScratchArena<128> arena;
    std::byte* previous_end = nullptr;
    for (std::size_t alignment = 1; alignment <= 1024; alignment *= 2) {
        auto* block = static_cast<std::byte*>(arena.allocate(5, alignment));
        EXPECT_EQ(reinterpret_cast<std::uintptr_t>(block) % alignment, 0u) << alignment;
        EXPECT_NE(block, previous_end);
        std::memset(block, 1, 5);
        previous_end = block;
    }
}

TEST(ScratchArena, LastBlock_GrowsInPlace) {
    ScratchArena<256> arena;
    void* block = arena.allocate(16, 8);

    EXPECT_EQ(arena.reallocate(block, 16, 200, 8), block);
    EXPECT_EQ(arena.reallocate(block, 200, 32, 8), block);

    void* next = arena.allocate(8, 8);
    EXPECT_EQ(static_cast<std::byte*>(next), static_cast<std::byte*>(block) + 32);
}

TEST(ScratchArena, EarlierBlock_MovesWithItsContent) {
    ScratchArena<256> arena;
    auto* first = static_cast<char*>(arena.allocate(4, 1));
    std::memcpy(first, "abc", 4);
    (void)arena.allocate(4, 1);
    EXPECT_EQ(arena.reallocate(first, 4, 4, 1), first);

    auto* moved = static_cast<char*>(arena.reallocate(first, 4, 64, 1));
    EXPECT_NE(moved, first);
    EXPECT_STREQ(moved, "abc");
}

TEST(ScratchArena, LastBlockReleased_IsReused) {
    ScratchArena<256> arena;
    void* first = arena.allocate(16, 8);
    void* second = arena.allocate(16, 8);

    arena.deallocate(first, 16, 8);
    EXPECT_NE(arena.allocate(16, 8), first);

    arena.reset();
    EXPECT_EQ(arena.allocate(16, 8), first);
    void* last = arena.allocate(16, 8);
    EXPECT_EQ(last, second);
    arena.deallocate(last, 16, 8);
    EXPECT_EQ(arena.allocate(16, 8), last);
}

TEST(ScratchArena, WithoutInlineBuffer_UsesTheParentFromTheStart) {
    CountingAllocator parent;
    ScratchArena<0> arena(&parent);
    EXPECT_EQ(parent.allocation_count(), 0u);

    EXPECT_NE(arena.allocate(10, 8), nullptr);
    EXPECT_EQ(parent.live_allocations(), 1u);

    arena.reset();
    EXPECT_EQ(parent.live_allocations(), 0u);
}

TEST(ScratchArena, NestedArena_BorrowsFromTheOuterOne) {
    CountingAllocator parent;
    ScratchArena<8192> outer(&parent);
    {
        ScratchArena<0> inner(&outer);
        EXPECT_NE(inner.allocate(100, 8), nullptr);
    }

    EXPECT_EQ(parent.allocation_count(), 0u);
}

TEST(ScratchArena, HugeRequest_ReturnsNullAndKeepsWorking) {
    ScratchArena<64> arena;

    EXPECT_EQ(arena.try_allocate(SIZE_MAX - 4, 8), nullptr);
    EXPECT_NE(arena.try_allocate(32, 8), nullptr);
}

TEST(ScratchArena, ParentRefusingLargeChunk_StillServesTheRequest) {
    SmallBlockAllocator parent;
    ScratchArena<0> arena(&parent);

    void* first = arena.try_allocate(100, 8);
    ASSERT_NE(first, nullptr);
    std::memset(first, 1, 100);
    void* second = arena.try_allocate(200, 64);
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(second) % 64, 0u);
    std::memset(second, 2, 200);
    EXPECT_EQ(arena.try_allocate(SmallBlockAllocator::LIMIT, 8), nullptr);
}
