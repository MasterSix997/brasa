#include <brasa_core/hash_set.hpp>
#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/string.hpp>

#include <gtest/gtest.h>

#include <set>
#include <type_traits>
#include <utility>

using namespace brasa;

namespace {
    static_assert(sizeof(HashSet<int>) == 2 * sizeof(void*) + 8);
    static_assert(std::is_same_v<decltype(*std::declval<HashSet<int>&>().begin()), const int&>);

    constinit HashSet<int> g_set;
}

TEST(HashSet, InsertAndErase_ReportChanges) {
    HashSet<int> set;
    EXPECT_TRUE(set.insert(1));
    EXPECT_FALSE(set.insert(1));
    EXPECT_TRUE(set.contains(1));
    EXPECT_TRUE(set.erase(1));
    EXPECT_FALSE(set.erase(1));
    EXPECT_TRUE(set.empty());
    EXPECT_FALSE(g_set.contains(1));
}

TEST(HashSet, Iteration_VisitsEachKeyOnce) {
    HashSet<int> set;
    std::set<int> expected;
    for (int key = 0; key < 500; ++key) {
        set.insert(key * 31);
        expected.insert(key * 31);
    }

    EXPECT_EQ(set.erase_if([](int key) { return key % 2 == 0; }), 250u);
    std::erase_if(expected, [](int key) { return key % 2 == 0; });
    std::multiset<int> visited;
    for (const int& key: set)
        visited.insert(key);

    EXPECT_EQ(std::multiset<int>(expected.begin(), expected.end()), visited);
}

TEST(HashSet, TextKeys_UseTheAllocatorOfTheSet) {
    memory::CountingAllocator allocator;
    {
        HashSet<String> set(&allocator);
        set.insert("a");
        EXPECT_TRUE(set.insert(String("b", &allocator)));
        EXPECT_FALSE(set.insert(String("a")));
        EXPECT_EQ(set.find("a")->allocator(), &allocator);
        EXPECT_EQ(set.find("c"), nullptr);

        const HashSet<String> copy = set.copy();
        set.clear();
        EXPECT_TRUE(copy.contains("a") && copy.contains("b"));
    }
    EXPECT_EQ(allocator.live_allocations(), 0u);
}
