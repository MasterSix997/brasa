#include <brasa_core/hash/fnv.hpp>
#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/name.hpp>
#include <brasa_core/name_table.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <type_traits>

using namespace brasa;
using namespace brasa::literals;

namespace {
    static_assert(sizeof(Name) == sizeof(std::uint64_t) && std::is_trivially_copyable_v<Name>);
    static_assert("Position"_name == Name("Position") && "Position"_name != "position"_name);
    static_assert("Position"_name.hash() == fnv1a64("Position"));
    static_assert(Name().empty() && ""_name == Name() && Name::from_hash("a"_name.hash()) == "a"_name);

    // The FNV-1a hash of this text is zero, the value that means no name.
    constexpr StringView ZERO_HASH_TEXT = "\xd5\x6b\xb9\x53\x42\x87\x08\x36";
    static_assert(fnv1a64(ZERO_HASH_TEXT) == 0);
    static_assert(Name(ZERO_HASH_TEXT).hash() == 1);

    // Two different texts with the same hash.
    constexpr StringView FIRST = "5b22bb769aa60f84";
    constexpr StringView SECOND = "48e2ce1d818e69df";
    static_assert(FIRST != SECOND && Name(FIRST) == Name(SECOND));
}

TEST(Name, FromText_MatchesTheLiteral) {
    const std::string text = "Position";
    EXPECT_EQ(Name(text), "Position"_name);
}

TEST(NameTable, Insert_StoresTheTextOnce) {
    NameTable table;
    const auto [name, status] = table.insert("Position");
    EXPECT_EQ(name, "Position"_name);
    EXPECT_EQ(status, NameStatus::Inserted);
    EXPECT_EQ(table.insert("Position").status, NameStatus::Existing);
    EXPECT_EQ(table.size(), 1u);
    EXPECT_EQ(table.find(name), "Position");
    EXPECT_TRUE(table.find("Velocity"_name).empty());
}

TEST(NameTable, Collision_KeepsTheFirstText) {
    NameTable table;
    static_cast<void>(table.insert(FIRST));
    const auto [name, status] = table.insert(SECOND);

    EXPECT_EQ(status, NameStatus::Collision);
    EXPECT_EQ(table.find(name), FIRST);
    EXPECT_EQ(table.insert(FIRST).status, NameStatus::Existing);
}

TEST(NameTable, EmptyText_IsNotStored) {
    NameTable table;
    const auto [name, status] = table.insert("");
    EXPECT_TRUE(name.empty());
    EXPECT_EQ(status, NameStatus::Existing);
    EXPECT_EQ(table.size(), 0u);
    EXPECT_FALSE(table.erase(Name()));
}

TEST(NameTable, Text_StaysValidWhileTheTableGrows) {
    NameTable table;
    const StringView first = table.find(table.insert("first").name);
    for (int index = 0; index < 1000; ++index)
        static_cast<void>(table.insert(String(std::to_string(index))));

    EXPECT_EQ(first, "first");
    EXPECT_STREQ(first.data(), "first");
    EXPECT_EQ(table.find("first"_name).data(), first.data());
}

TEST(NameTable, EraseAndClear_FreeTheTexts) {
    memory::CountingAllocator allocator;
    {
        NameTable table(&allocator);
        static_cast<void>(table.insert("a"));
        static_cast<void>(table.insert("b"));
        EXPECT_EQ(allocator.live_allocations(), 3u);
        EXPECT_TRUE(table.erase("a"_name));
        EXPECT_FALSE(table.erase("a"_name));
        EXPECT_EQ(allocator.live_allocations(), 2u);
        table.clear();
        EXPECT_EQ(table.size(), 0u);
        EXPECT_TRUE(table.find("b"_name).empty());
    }
    EXPECT_EQ(allocator.live_allocations(), 0u);
}
