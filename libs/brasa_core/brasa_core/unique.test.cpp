#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/memory/create.hpp>
#include <brasa_core/type/relocatable.hpp>
#include <brasa_core/unique.hpp>

#include <gtest/gtest.h>

#include <type_traits>
#include <utility>

using namespace brasa;

namespace {
    struct Base {};
    struct Derived : Base {};

    struct Node {
        int value = 0;
        Unique<Node> next;
    };

    static_assert(sizeof(Unique<int>) == 2 * sizeof(void*));
    static_assert(is_trivially_relocatable_v<Unique<int>>);
    static_assert(is_zero_constructible_v<Unique<int>>);
    static_assert(!std::is_copy_constructible_v<Unique<int>>);
    static_assert(!std::is_convertible_v<Unique<Derived>, Unique<Base>>);
}

TEST(Unique, Empty_HoldsNothing) {
    const Unique<int> owner;

    EXPECT_FALSE(owner);
    EXPECT_EQ(owner.get(), nullptr);
}

TEST(Unique, Destruction_ReturnsObjectToItsAllocator) {
    memory::CountingAllocator allocator;
    {
        const auto owner = make_unique_in<int>(&allocator, 42);
        EXPECT_EQ(*owner, 42);
        EXPECT_EQ(owner.allocator(), &allocator);
        EXPECT_EQ(allocator.live_bytes(), sizeof(int));
    }

    EXPECT_EQ(allocator.live_allocations(), 0u);
}

TEST(Unique, Move_TransfersObjectAndAllocator) {
    memory::CountingAllocator first;
    memory::CountingAllocator second;
    auto source = make_unique_in<int>(&first, 1);
    auto target = make_unique_in<int>(&second, 2);

    target = std::move(source);

    EXPECT_EQ(*target, 1);
    EXPECT_EQ(second.live_allocations(), 0u);
    EXPECT_EQ(first.live_allocations(), 1u);

    target = Unique<int>{};
    EXPECT_EQ(first.live_allocations(), 0u);
}

TEST(Unique, MoveToItself_KeepsObject) {
    auto owner = make_unique<int>(3);
    auto& alias = owner;

    owner = std::move(alias);

    ASSERT_TRUE(owner);
    EXPECT_EQ(*owner, 3);
}

TEST(Unique, Release_LeavesTheCallerWithTheObject) {
    memory::CountingAllocator allocator;
    auto owner = make_unique_in<int>(&allocator, 5);

    int* object = owner.release();
    EXPECT_FALSE(owner);
    EXPECT_EQ(allocator.live_allocations(), 1u);

    memory::destroy(owner.allocator(), object);
    EXPECT_EQ(allocator.live_allocations(), 0u);
}

TEST(Unique, ConstObject_IsReleased) {
    memory::CountingAllocator allocator;
    {
        const auto owner = make_unique_in<const int>(&allocator, 9);
        EXPECT_EQ(*owner, 9);
    }

    EXPECT_EQ(allocator.live_allocations(), 0u);
}

TEST(Unique, RecursiveType_CanOwnItself) {
    auto node = make_unique<Node>(1, make_unique<Node>(2, Unique<Node>{}));

    EXPECT_EQ(node->next->value, 2);
}

#if !defined(NDEBUG)
TEST(UniqueDeathTest, EmptyAccess_IsRejected) {
    const Unique<Node> owner;

    EXPECT_DEATH((void)*owner, "Unique holds no object");
    EXPECT_DEATH((void)owner->value, "Unique holds no object");
}
#endif
