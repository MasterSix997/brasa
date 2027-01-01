#include <brasa_core/optional.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/type/relocatable.hpp>
#include <brasa_core/unique.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>
#include <utility>

using namespace brasa;

namespace {
    struct Vector3 {
        float x, y, z;
    };

    // Counts the live objects. At the end of a test, `live` is above zero if one leaked and below zero if one was destroyed twice.
    struct Tracked {
        explicit Tracked(int number) noexcept
            : value(number) {
            ++live;
        }

        Tracked(const Tracked& other) noexcept
            : value(other.value) {
            ++live;
            ++copies;
        }

        Tracked(Tracked&& other) noexcept
            : value(std::exchange(other.value, -1)) {
            ++live;
        }

        Tracked& operator=(const Tracked& other) noexcept = default;

        Tracked& operator=(Tracked&& other) noexcept {
            value = std::exchange(other.value, -1);
            return *this;
        }

        ~Tracked() { --live; }

        int value;
        static inline int live = 0;
        static inline int copies = 0;
    };

    static_assert(std::is_trivially_copyable_v<Optional<Vector3>>);
    static_assert(std::is_trivially_destructible_v<Optional<Vector3>>);
    static_assert(!std::is_trivially_copyable_v<Optional<std::string>>);
    static_assert(!std::is_copy_constructible_v<Optional<Unique<int>>>);
    static_assert(!std::is_copy_assignable_v<Optional<Unique<int>>>);
    static_assert(std::is_nothrow_move_constructible_v<Optional<Unique<int>>>);
    static_assert(is_trivially_relocatable_v<Optional<Unique<int>>>);
    static_assert(sizeof(Optional<std::uint32_t>) == 8);
    static_assert(sizeof(Optional<std::uint8_t>) == 2);

    constexpr Optional<int> NUMBER = 4;
    static_assert(NUMBER.has_value() && *NUMBER == 4);
    static_assert(Optional<int>(none).value_or(7) == 7);
}

TEST(Optional, Empty_HasNoValue) {
    const Optional<int> by_default;
    const Optional<int> by_none = none;

    EXPECT_FALSE(by_default.has_value());
    EXPECT_FALSE(by_none);
    EXPECT_EQ(by_default.value_or(3), 3);
}

TEST(Optional, ZeroedBytes_AreEmpty) {
    Optional<Vector3> optional = Vector3{1, 2, 3};
    std::memset(static_cast<void*>(&optional), 0, sizeof(optional));

    EXPECT_FALSE(optional.has_value());
}

TEST(Optional, Value_CanBeReadAndChanged) {
    Optional<Vector3> optional = Vector3{1, 2, 3};

    optional->x = 10;
    (*optional).y = 20;

    EXPECT_EQ(optional.value().x, 10);
    EXPECT_EQ(std::as_const(optional)->y, 20);
}

TEST(Optional, Objects_AreDestroyedOnce) {
    ASSERT_EQ(Tracked::live, 0);
    {
        Optional<Tracked> first = Tracked(1);
        EXPECT_EQ(Tracked::live, 1);

        Optional<Tracked> second = first;
        EXPECT_EQ(Tracked::live, 2);

        first.emplace(5);
        EXPECT_EQ(Tracked::live, 2);
        EXPECT_EQ(first->value, 5);

        second.reset();
        second.reset();
        EXPECT_FALSE(second);
        EXPECT_EQ(Tracked::live, 1);
    }

    EXPECT_EQ(Tracked::live, 0);
}

TEST(Optional, ValueOr_DoesNotCopyTheFallback) {
    const Optional<Tracked> empty;
    Tracked::copies = 0;

    EXPECT_EQ(empty.value_or(Tracked(8)).value, 8);
    EXPECT_EQ(Tracked::copies, 0);
}

TEST(Optional, Assignment_CoversEveryCombination) {
    {
        Optional<Tracked> full = Tracked(1);
        Optional<Tracked> empty;

        empty = full;
        EXPECT_EQ(empty->value, 1);

        full = Optional<Tracked>(Tracked(2));
        EXPECT_EQ(full->value, 2);

        full = none;
        EXPECT_FALSE(full);

        full = Optional<Tracked>();
        EXPECT_FALSE(full);

        auto& alias = empty;
        empty = alias;
        EXPECT_EQ(empty->value, 1);
        EXPECT_EQ(Tracked::live, 1);
    }

    EXPECT_EQ(Tracked::live, 0);
}

TEST(Optional, Move_LeavesAMovedFromValue) {
    Optional<Unique<int>> source = make_unique<int>(3);

    const Optional<Unique<int>> target = std::move(source);

    EXPECT_EQ(**target, 3);
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): the state after the move is what is tested.
    ASSERT_TRUE(source.has_value());
    EXPECT_FALSE(*source);
}

#if !defined(NDEBUG)
TEST(OptionalDeathTest, EmptyAccess_IsRejected) {
    Optional<Vector3> optional;

    EXPECT_DEATH((void)optional.value(), "optional is empty");
    EXPECT_DEATH((void)*optional, "optional is empty");
    EXPECT_DEATH((void)optional->x, "optional is empty");
}
#endif

TEST(Optional, Copy_CopiesValueWithoutCopyConstructor) {
    const Optional<String> original(String("text"));
    const Optional<String> copy = original.copy();

    ASSERT_TRUE(copy.has_value());
    EXPECT_EQ(*copy, "text");
    EXPECT_EQ(*original, "text");
    EXPECT_NE(copy->data(), original->data());
}

TEST(Optional, CopyOfEmpty_IsEmpty) {
    EXPECT_FALSE(Optional<String>().copy().has_value());
}

TEST(Optional, Equality_ComparesPresenceAndValue) {
    const Optional<int> three(3);
    const Optional<int> four(4);
    const Optional<int> empty;

    EXPECT_TRUE(three == Optional<int>(3));
    EXPECT_FALSE(three == four);
    EXPECT_FALSE(three == empty);
    EXPECT_FALSE(empty == three);
    EXPECT_TRUE(empty == Optional<int>());
}

TEST(Optional, EqualityWithValue_IsFalseWhenEmpty) {
    const Optional<int> zero(0);
    const Optional<int> empty;

    EXPECT_TRUE(zero == 0);
    EXPECT_TRUE(0 == zero);
    EXPECT_TRUE(zero != 1);
    EXPECT_FALSE(empty == 0);
    EXPECT_TRUE(empty == none);
    EXPECT_TRUE(zero != none);
}

TEST(Optional, EqualityWithAnotherType_UsesComparisonOfValue) {
    const Optional<String> name(String("Player"));

    EXPECT_TRUE(name == "Player");
    EXPECT_TRUE(name == StringView("Player"));
    EXPECT_FALSE(name == "Enemy");
    EXPECT_TRUE(name == Optional<StringView>("Player"));
}
