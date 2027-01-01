#include <brasa_core/container/detail/hash_table_data.hpp>
#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/fixed_string.hpp>
#include <brasa_core/hash/default_hash.hpp>
#include <brasa_core/hash_map.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/type/relocatable.hpp>
#include <brasa_core/unique.hpp>
#include <brasa_core/vector.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace brasa;

namespace {
    static_assert(sizeof(HashMap<int, int>) == 2 * sizeof(void*) + 8 && sizeof(HashMap<int, int>) == sizeof(HashMap<String, String>));
    static_assert(!std::is_copy_constructible_v<HashMap<int, int>> && std::is_nothrow_move_constructible_v<HashMap<int, int>>);
    static_assert(CopyableElement<HashMap<String, Vector<int>>> && !CopyableElement<HashMap<int, Unique<int>>>);

    constinit HashMap<int, int> g_map;

    struct Node {
        int value = 0;
        HashMap<int, Node> children;
    };

    // Every search starts at one of the last positions of the table, so the entries form a long group that continues at the beginning.
    struct PoorHash {
        constexpr std::uint64_t operator()(int key) const noexcept {
            const std::uint64_t mixed = UINT64_MAX - (static_cast<std::uint64_t>(key % 3) << 58);
            // The table multiplies the hash by a constant. This is its inverse, so the result of that multiplication is `mixed`.
            return mixed * 0xf1de83e19937733du;
        }
    };

    static_assert([] {
        for (int key = 0; key < 3; ++key) {
            if (detail::hash_position(PoorHash{}(key), 64).index != 63u - static_cast<unsigned>(key))
                return false;
        }

        return true;
    }());

    struct Cell {
        int x;
        int y;

        bool operator==(const Cell&) const = default;
        [[nodiscard]] std::uint64_t hash() const noexcept {
            return hash_combine(static_cast<std::uint64_t>(x), static_cast<std::uint64_t>(y));
        }
    };

    struct alignas(64) Wide {
        int value;
        int unused[15];
    };

    class FailingAllocator final : public memory::AllocatorImpl<FailingAllocator> {
    public:
        static void* do_allocate(std::size_t, std::size_t) noexcept { return nullptr; }

        static void* do_reallocate(void*, std::size_t, std::size_t, std::size_t) noexcept { return nullptr; }

        static void do_deallocate(void*, std::size_t, std::size_t) noexcept {}
    };

    int g_live = 0;

    struct Tracked {
        explicit Tracked(int number)
            : value(number) {
            ++g_live;
        }

        Tracked(Tracked&& other) noexcept
            : value(std::exchange(other.value, -1)) {
            ++g_live;
        }

        Tracked& operator=(Tracked&& other) noexcept {
            value = std::exchange(other.value, -1);
            return *this;
        }

        ~Tracked() { --g_live; }

        int value;
    };

    template<typename Map>
    std::vector<int> keys_of(const Map& map) {
        std::vector<int> keys;
        for (const auto [key, value]: map)
            keys.push_back(key);

        return keys;
    }

    template<typename Map>
    void expect_same_entries(const Map& map, const std::unordered_map<int, int>& expected) {
        ASSERT_EQ(map.size(), expected.size());
        std::size_t visited = 0;
        for (const auto [key, value]: map) {
            const auto found = expected.find(key);
            ASSERT_TRUE(found != expected.end() && found->second == value);
            ++visited;
        }

        ASSERT_EQ(visited, expected.size());
        for (const auto& [key, value]: expected) {
            const int* const found = map.find(key);
            ASSERT_TRUE(found != nullptr && *found == value);
        }
    }

    template<typename Hash>
    void compare_with_std(int key_count, int step_count) {
        HashMap<int, int, Hash> map;
        std::unordered_map<int, int> expected;
        std::mt19937 random(7);
        for (int step = 0; step < step_count; ++step) {
            const int key = static_cast<int>(random() % static_cast<unsigned>(key_count));
            switch (random() % 6) {
            case 0:
            case 1: ASSERT_EQ(map.insert(key, step).inserted, expected.emplace(key, step).second); break;
            case 2: ASSERT_EQ(map.insert_or_assign(key, step).inserted, expected.insert_or_assign(key, step).second); break;
            case 3:
            case 4: ASSERT_EQ(map.erase(key), expected.erase(key) != 0); break;
            default: {
                const int divisor = static_cast<int>(random() % 7) + 2;
                const auto selected = [divisor](int item) { return item % divisor == 0; };
                std::unordered_map<int, int> visits;
                const auto removed = map.erase_if([&](const int& item, int&) { return ++visits[item], selected(item); });
                for (const auto& [item, count]: visits)
                    ASSERT_EQ(count, 1);

                ASSERT_EQ(visits.size(), expected.size());
                ASSERT_EQ(removed, std::erase_if(expected, [&](const auto& entry) { return selected(entry.first); }));
                break;
            }
            }

            if (step % 16 == 0)
                expect_same_entries(map, expected);
        }

        expect_same_entries(map, expected);
    }
}

BRASA_TRIVIALLY_RELOCATABLE(Node);
BRASA_TRIVIALLY_RELOCATABLE(Tracked);

TEST(HashMap, Empty_DoesNotAllocate) {
    memory::CountingAllocator allocator;
    HashMap<int, int> map(&allocator);

    EXPECT_EQ(map.find(1), nullptr);
    EXPECT_FALSE(map.erase(1));
    EXPECT_EQ(map.erase_if([](int, int) { return true; }), 0u);
    EXPECT_EQ(map.begin(), map.end());
    map.clear();
    map.reset();
    EXPECT_TRUE(map.copy().empty());
    EXPECT_EQ(allocator.allocation_count(), 0u);
    EXPECT_TRUE(g_map.empty());
}

TEST(HashMap, RandomOperations_MatchStdUnorderedMap) {
    compare_with_std<DefaultHash<int>>(400, 6000);
    compare_with_std<DefaultHash<int>>(12, 3000);
}

TEST(HashMap, RandomOperationsWithPoorHash_MatchStdUnorderedMap) {
    compare_with_std<PoorHash>(60, 6000);
}

TEST(HashMap, Insert_KeepsTheExistingValue) {
    HashMap<int, int> map;
    EXPECT_TRUE(map.insert(1, 10).inserted);
    const auto [value, inserted] = map.insert(1, 20);
    EXPECT_FALSE(inserted);
    EXPECT_EQ(value, 10);
    EXPECT_FALSE(map.insert_or_assign(1, 30).inserted);
    EXPECT_EQ(*map.find(1), 30);
}

TEST(HashMap, FindOrEmplace_ConstructsOnlyNewValues) {
    g_live = 0;
    {
        HashMap<int, Tracked> map;
        map.find_or_emplace(1, 10).value.value += 1;
        EXPECT_EQ(g_live, 1);
        EXPECT_FALSE(map.find_or_emplace(1, 99).inserted);
        EXPECT_EQ(map.find(1)->value, 11);
    }
    EXPECT_EQ(g_live, 0);
}

TEST(HashMap, EveryRemoval_DestroysTheValues) {
    g_live = 0;
    HashMap<int, Tracked> map;
    for (int key = 0; key < 100; ++key)
        map.insert_new(key, Tracked(key));

    EXPECT_EQ(g_live, 100);
    map.erase(5);
    map.insert_or_assign(6, Tracked(60));
    EXPECT_EQ(g_live, 99);
    map.erase_if([](int key, const Tracked&) { return key >= 50; });
    EXPECT_EQ(g_live, 49);
    map.clear();
    EXPECT_EQ(g_live, 0);
    EXPECT_GE(map.capacity(), 100u);
    map.insert_new(1, Tracked(1));
    map.reset();
    EXPECT_EQ(g_live, 0);
    EXPECT_EQ(map.capacity(), 0u);
}

TEST(HashMap, Reserve_AvoidsLaterAllocations) {
    memory::CountingAllocator allocator;
    HashMap<int, int> map(&allocator);
    map.reserve(100);
    const std::uint32_t capacity = map.capacity();
    EXPECT_GE(capacity, 100u);
    for (std::uint32_t key = 0; key < capacity; ++key)
        map.insert_new(static_cast<int>(key), 0);

    EXPECT_EQ(allocator.allocation_count(), 1u);
}

TEST(HashMap, TryReserve_ReportsSizesThatAreTooLarge) {
    HashMap<int, int> map;
    map.insert(1, 2);
    EXPECT_FALSE(map.try_reserve(UINT32_MAX));
    EXPECT_EQ(*map.find(1), 2);
    EXPECT_TRUE(map.try_reserve(50));
    EXPECT_EQ(*map.find(1), 2);
}

TEST(HashMap, TextKeys_AreFoundWithoutCreatingAString) {
    memory::CountingAllocator allocator;
    HashMap<String, int> map(&allocator);
    map.insert("first", 1);
    EXPECT_EQ(map.begin().operator*().key.allocator(), &allocator);
    const std::size_t allocations = allocator.allocation_count();

    EXPECT_FALSE(map.insert("first", 2).inserted);
    EXPECT_EQ(*map.find("first"), 1);
    EXPECT_EQ(*map.find(FixedString32("first")), 1);
    EXPECT_EQ(*map.find(String("first")), 1);
    EXPECT_FALSE(map.contains("second"));
    EXPECT_EQ(allocator.allocation_count(), allocations);
}

TEST(HashMap, MovedKey_IsTakenOnlyWhenAdded) {
    HashMap<String, int> map;
    String key("first");
    const char* const text = key.data();
    map.insert(std::move(key), 1);
    EXPECT_EQ((*map.begin()).key.data(), text);

    String repeated("first");
    EXPECT_FALSE(map.insert(std::move(repeated), 2).inserted);
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): a key that is not added must not be moved.
    EXPECT_FALSE(map.find_or_emplace(std::move(repeated), 2).inserted);
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): a key that is not added must not be moved.
    EXPECT_EQ(repeated, "first");
}

TEST(HashMap, OtherTextKeys_Work) {
    HashMap<StringView, int> views;
    HashMap<FixedString32, int> fixed;
    views.insert("a", 1);
    fixed.insert("a", 1);
    EXPECT_TRUE(views.contains(String("a")) && fixed.contains("a"));
}

TEST(HashMap, KeyWithHashFunction_Works) {
    HashMap<Cell, int> map;
    for (int x = 0; x < 20; ++x) {
        for (int y = 0; y < 20; ++y)
            map.insert_new({x, y}, x * y);
    }

    EXPECT_EQ(*map.find({7, 8}), 56);
    EXPECT_FALSE(map.contains({20, 0}));
}

TEST(HashMap, ArgumentsInsideTheMap_SurviveGrowth) {
    HashMap<int, int> map;
    for (int key = 0; key < 200; ++key) {
        const int& number = map.insert_new(key, key + 1000);
        // The key and the value are the same reference to an entry, which moves when the table grows.
        map.find_or_emplace(number, number);
        ASSERT_NE(map.find(key + 1000), nullptr);
        ASSERT_EQ(*map.find(key + 1000), key + 1000);
    }
}

TEST(HashMap, EraseByStoredKey_Works) {
    HashMap<String, int> map;
    map.insert("a", 1);
    map.insert("b", 2);
    while (!map.empty())
        EXPECT_TRUE(map.erase((*map.begin()).key));
}

TEST(HashMap, SameOperations_GiveTheSameOrder) {
    HashMap<int, int> first;
    HashMap<int, int> second;
    for (HashMap<int, int>* const map: {&first, &second}) {
        for (int key = 0; key < 300; ++key)
            map->insert(key * 7919, key);

        map->erase_if([](int, int value) { return value % 3 == 0; });
    }

    EXPECT_EQ(keys_of(first), keys_of(second));
    first.reserve(5000);
    EXPECT_EQ(keys_of(first), keys_of(first.copy()));
}

TEST(HashMap, Copy_CopiesNestedContainers) {
    memory::CountingAllocator allocator;
    HashMap<String, Vector<int>> map;
    for (int key = 0; key < 50; ++key)
        map.insert(String(std::to_string(key)), Vector<int>()).value.push_back(key);

    HashMap<String, Vector<int>> copy = map.copy(&allocator);
    EXPECT_EQ(copy.allocator(), &allocator);
    copy.find("7")->push_back(70);
    EXPECT_EQ(map.find("7")->size(), 1u);
    EXPECT_EQ((*copy.find("49"))[0], 49);
}

TEST(HashMap, Move_TakesEntriesAndAllocator) {
    memory::CountingAllocator allocator;
    HashMap<int, int> source(&allocator);
    source.insert(1, 2);
    const int* const value = source.find(1);
    HashMap<int, int> target;
    target.insert(3, 4);
    target = std::move(source);

    EXPECT_EQ(target.find(1), value);
    EXPECT_EQ(target.allocator(), &allocator);
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): the state after the move is what is tested.
    EXPECT_TRUE(source.empty());
    // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move): a moved-from map accepts new entries.
    source.insert(5, 6);
    EXPECT_EQ(*source.find(5), 6);
}

TEST(HashMap, Iteration_CanChangeValues) {
    HashMap<int, int> map;
    for (int key = 0; key < 10; ++key)
        map.insert(key, key);

    for (auto [key, value]: map)
        value *= 2;

    EXPECT_EQ(*map.find(9), 18);
}

TEST(HashMap, MapOfItself_Works) {
    Node root;
    root.children.insert(1, Node{.value = 5, .children = {}}).value.children.insert(2, Node{.value = 6, .children = {}});
    EXPECT_EQ(root.children.find(1)->children.find(2)->value, 6);
}

TEST(HashMap, OverAlignedValues_StayAligned) {
    HashMap<int, Wide> map;
    for (int key = 0; key < 50; ++key) {
        const Wide& value = map.insert(key, Wide{.value = key, .unused = {}}).value;
        ASSERT_EQ(reinterpret_cast<std::uintptr_t>(&value) % alignof(Wide), 0u);
    }

    EXPECT_EQ(map.find(49)->value, 49);
}

TEST(HashMapDeathTest, OutOfMemory_ReportsTheSizeOfTheBlock) {
    FailingAllocator allocator;
    HashMap<int, int> map(&allocator);
    EXPECT_FALSE(map.try_reserve(1));
    // Room for 8 entries, their control bytes and the byte that ends the block.
    EXPECT_DEATH(map.insert(1, 1), "hash table cannot grow .size 73, alignment 4.");
}

TEST(HashMapDeathTest, DuplicateKey_IsReportedInEveryBuild) {
    HashMap<int, int> map;
    map.insert_new(1, 1);
    EXPECT_DEATH(map.insert_new(1, 2), "key is already in the hash map");
}

#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
TEST(HashMap, ThrowingConstructor_KeepsTheEntries) {
    struct Thrower {
        explicit Thrower(int number)
            : value(number) {
            if (number < 0)
                throw number;
        }

        int value;
    };

    memory::CountingAllocator allocator;
    {
        HashMap<String, Thrower> map(&allocator);
        // Some of these insertions find free room and others make the table grow, so the exception happens in both cases.
        for (int key = 0; key < 100; ++key) {
            const String text(std::to_string(key));
            EXPECT_THROW(map.find_or_emplace(text, -1), int);
            ASSERT_FALSE(map.contains(text));

            String moved(text.view());
            EXPECT_THROW(map.find_or_emplace(std::move(moved), -1), int);
            // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): a key that is not added must not be moved.
            ASSERT_EQ(moved, text);
            ASSERT_EQ(map.find_or_emplace(text, key).value.value, key);
        }

        EXPECT_EQ(map.size(), 100u);
    }
    EXPECT_EQ(allocator.live_allocations(), 0u);
}
#endif
