#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/memory/std_adapter.hpp>

#include <gtest/gtest.h>

#include <functional>
#include <map>
#include <utility>
#include <vector>

using namespace brasa::memory;

TEST(StdAdapter, Containers_UseTheAllocator) {
    CountingAllocator allocator;
    {
        std::vector<int, StdAdapter<int>> values(StdAdapter<int>{&allocator});
        values.assign(100, 7);
        std::map<int, int, std::less<>, StdAdapter<std::pair<const int, int>>> map(StdAdapter<std::pair<const int, int>>{&allocator});
        map[1] = 2;

        EXPECT_GE(allocator.live_bytes(), 100 * sizeof(int));
        EXPECT_GE(allocator.live_allocations(), 2u);
    }

    EXPECT_EQ(allocator.live_allocations(), 0u);
}

TEST(StdAdapter, Equality_ComparesTheResolvedAllocator) {
    CountingAllocator allocator;

    EXPECT_TRUE(StdAdapter<int>{} == StdAdapter<char>{&default_allocator()});
    EXPECT_FALSE(StdAdapter<int>{} == StdAdapter<int>{&allocator});
}
