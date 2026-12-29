#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/memory/create.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <utility>

using namespace brasa::memory;

namespace {
    struct alignas(64) Tracked {
        explicit Tracked(int* counter) noexcept
            : live(counter) {
            ++*live;
        }

        Tracked(const Tracked&) = delete;
        Tracked& operator=(const Tracked&) = delete;

        ~Tracked() { --*live; }

        int* live;
        std::byte padding[64 - sizeof(int*)] = {};
    };

    struct Pair {
        int first;
        int second;
    };
}

TEST(Create, Object_IsAlignedConstructedAndDestroyed) {
    CountingAllocator allocator;
    int live = 0;

    auto* object = create<Tracked>(&allocator, &live);
    EXPECT_EQ(live, 1);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(object) % 64, 0u);
    EXPECT_EQ(allocator.live_bytes(), sizeof(Tracked));

    destroy(&allocator, object);
    EXPECT_EQ(live, 0);
    EXPECT_EQ(allocator.live_allocations(), 0u);
}

TEST(Create, Aggregate_AcceptsItsMembers) {
    auto* pair = create<Pair>(nullptr, 1, 2);

    EXPECT_EQ(pair->second, 2);
    destroy(nullptr, pair);
    destroy<Pair>(nullptr, nullptr);
}

TEST(Create, Array_HasRawStorageForEveryElement) {
    CountingAllocator allocator;

    auto* values = allocate_array<int>(&allocator, 10);
    EXPECT_EQ(allocator.live_bytes(), 10 * sizeof(int));

    deallocate_array(&allocator, values, 10);
    EXPECT_EQ(allocator.live_allocations(), 0u);
    EXPECT_EQ(allocate_array<int>(&allocator, 0), nullptr);
}

TEST(Create, ConstTypes_AreReleased) {
    CountingAllocator allocator;

    destroy(&allocator, create<const int>(&allocator, 7));
    deallocate_array(&allocator, allocate_array<const int>(&allocator, 3), 3);
    EXPECT_EQ(allocator.live_allocations(), 0u);
}

#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
namespace {
    struct Throwing {
        Throwing() { throw 1; }
    };
}

TEST(Create, ThrowingConstructor_ReturnsTheBlock) {
    CountingAllocator allocator;

    EXPECT_THROW((void)create<Throwing>(&allocator), int);
    EXPECT_EQ(allocator.live_allocations(), 0u);
}
#endif
