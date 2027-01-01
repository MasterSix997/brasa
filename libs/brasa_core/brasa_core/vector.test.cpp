#include <brasa_core/c/vector.h>
#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/type/relocatable.hpp>
#include <brasa_core/unique.hpp>
#include <brasa_core/vector.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

using namespace brasa;

namespace {
    struct Node {
        int value = 0;
        Vector<Node> children;
    };

    struct alignas(64) Wide {
        int value;
        int unused[15];
    };

    static_assert(!std::is_copy_constructible_v<Vector<int>> && !std::is_copy_assignable_v<Vector<int>>);
    static_assert(std::is_nothrow_move_constructible_v<Vector<int>> && std::is_nothrow_move_assignable_v<Vector<int>>);
    static_assert(CopyableElement<Vector<int>> && !CopyableElement<Unique<int>>);

    constinit Vector<int> g_vector;
}

BRASA_TRIVIALLY_RELOCATABLE(Node);

TEST(Vector, Construction_DoesNotAllocate) {
    memory::CountingAllocator allocator;
    const Vector<int> vector(&allocator);

    EXPECT_EQ(allocator.allocation_count(), 0u);
    EXPECT_EQ(vector.capacity(), 0u);
    EXPECT_EQ(vector.data(), nullptr);
    EXPECT_TRUE(g_vector.empty());
}

TEST(Vector, Reserve_AllocatesOnce) {
    memory::CountingAllocator allocator;
    Vector<int> vector(&allocator);

    vector.reserve(100);
    EXPECT_EQ(vector.capacity(), 100u);
    for (int index = 0; index < 100; ++index)
        vector.push_back(index);

    vector.reserve(10);
    vector.clear();
    EXPECT_EQ(vector.capacity(), 100u);
    EXPECT_EQ(allocator.allocation_count(), 1u);
}

TEST(Vector, Growth_AllocatesFewTimes) {
    memory::CountingAllocator allocator;
    Vector<int> vector(&allocator);
    for (int index = 0; index < 1000; ++index)
        vector.push_back(index);

    EXPECT_LE(allocator.allocation_count(), 10u);
}

TEST(Vector, ShrinkAndReset_FreeMemory) {
    memory::CountingAllocator allocator;
    Vector<int> vector(&allocator);
    vector.append({1, 2, 3});
    vector.reserve(50);

    vector.shrink_to_fit();
    EXPECT_EQ(allocator.live_bytes(), 3 * sizeof(int));
    EXPECT_EQ(vector[2], 3);

    vector.clear();
    vector.shrink_to_fit();
    EXPECT_EQ(allocator.live_allocations(), 0u);

    vector.push_back(1);
    vector.reset();
    EXPECT_EQ(allocator.live_allocations(), 0u);
    EXPECT_EQ(vector.allocator(), &allocator);
}

TEST(Vector, Move_TakesBlockAndAllocator) {
    memory::CountingAllocator first;
    memory::CountingAllocator second;
    Vector<int> source(&first);
    source.push_back(1);
    const int* const block = source.data();
    Vector<int> target(&second);
    target.push_back(2);

    target = std::move(source);

    EXPECT_EQ(target.data(), block);
    EXPECT_EQ(target.allocator(), &first);
    EXPECT_EQ(second.live_allocations(), 0u);
}

TEST(Vector, Copy_UsesTheChosenAllocator) {
    memory::CountingAllocator first;
    memory::CountingAllocator second;
    Vector<int> source(&first);
    source.append({1, 2, 3});

    const Vector<int> same = source.copy();
    const Vector<int> other = source.copy(&second);

    EXPECT_EQ(same.allocator(), &first);
    EXPECT_EQ(other.allocator(), &second);
    EXPECT_EQ(second.live_bytes(), 3 * sizeof(int));
}

TEST(Vector, NestedVectors_AreCopied) {
    Vector<Vector<int>> outer;
    outer.emplace_back().append({1, 2});
    outer.emplace_back().append({3});

    Vector<Vector<int>> copied = outer.copy();
    outer[0][0] = 100;

    ASSERT_EQ(copied.size(), 2u);
    EXPECT_EQ(copied[0][0], 1);
    EXPECT_EQ(copied[1][0], 3);
}

TEST(Vector, IncompleteElement_AllowsTrees) {
    Node root;
    for (int index = 0; index < 20; ++index)
        root.children.emplace_back().value = index;

    root.children[3].children.push_back(Node{.value = 33, .children = {}});

    EXPECT_EQ(root.children[3].children[0].value, 33);
    EXPECT_EQ(root.children[19].value, 19);
}

TEST(Vector, MoveOnlyElements_AreAccepted) {
    Vector<Unique<int>> vector;
    for (int index = 0; index < 10; ++index)
        vector.push_back(make_unique<int>(index));

    vector.erase(0);
    EXPECT_EQ(*vector[0], 1);
}

TEST(Vector, OveralignedElements_StayAligned) {
    Vector<Wide> vector;
    for (int index = 0; index < 20; ++index) {
        vector.push_back(Wide{.value = index, .unused = {}});
        ASSERT_EQ(reinterpret_cast<std::uintptr_t>(vector.data()) % 64, 0u);
    }

    EXPECT_EQ(vector[19].value, 19);
}

TEST(Vector, FailedAllocation_ChangesNothing) {
    // Allocates only the first block, and never resizes it.
    struct OneBlock final : memory::AllocatorImpl<OneBlock> {
        void* do_allocate(std::size_t size, std::size_t alignment) noexcept {
            return std::exchange(used, true) ? nullptr : memory::default_allocator().try_allocate(size, alignment);
        }

        static void* do_reallocate(void*, std::size_t, std::size_t, std::size_t) noexcept { return nullptr; }

        static void do_deallocate(void* pointer, std::size_t size, std::size_t alignment) noexcept {
            memory::default_allocator().deallocate(pointer, size, alignment);
        }

        bool used = false;
    };

    OneBlock allocator;
    Vector<Unique<int>> vector(&allocator);
    ASSERT_TRUE(vector.try_reserve(2));
    vector.push_back(make_unique<int>(1));
    EXPECT_TRUE(vector.try_push_back(make_unique<int>(2)));

    Unique<int> value = make_unique<int>(3);
    EXPECT_FALSE(vector.try_push_back(std::move(value)));
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): a failed insertion must not take the value.
    EXPECT_EQ(*value, 3);
    EXPECT_FALSE(vector.try_reserve(3));
    EXPECT_EQ(vector.size(), 2u);
    EXPECT_EQ(*vector[1], 2);
    EXPECT_DEATH(vector.push_back(make_unique<int>(4)), "vector cannot grow");
}

TEST(Vector, Raw_IsTheSameObject) {
    Vector<int> vector;
    vector.push_back(5);

    brasa_vector_t& raw = vector.raw();
    EXPECT_EQ(raw.data, vector.data());
    EXPECT_EQ(raw.count, 1u);
    EXPECT_EQ(&Vector<int>::from_raw(raw), &vector);

    brasa_vector_t zeroed = {};
    Vector<int>::from_raw(zeroed).push_back(3);
    EXPECT_EQ(zeroed.count, 1u);
    Vector<int>::from_raw(zeroed).reset();
}
