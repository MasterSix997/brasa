#include <brasa_core/fixed_vector.hpp>
#include <brasa_core/unique.hpp>
#include <brasa_core/vector.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <stdexcept> // IWYU pragma: keep
#include <type_traits>
#include <utility>

using namespace brasa;

namespace {
    struct alignas(16) Block {
        std::uint64_t first;
        std::uint64_t second;
    };

    static_assert(std::is_trivially_copyable_v<FixedVector<int, 8>>);
    static_assert(std::is_trivially_copyable_v<FixedVector<Block, 3>>);
    static_assert(!std::is_trivially_copyable_v<FixedVector<Vector<int>, 2>>);
    static_assert(!std::is_copy_constructible_v<FixedVector<Unique<int>, 2>>);
    static_assert(std::is_nothrow_move_constructible_v<FixedVector<Unique<int>, 2>>);

#if defined(__cpp_exceptions)
    // Changes its storage before throwing.
    struct ThrowingCopy {
        explicit ThrowingCopy(int number) noexcept
            : value(number) {}

        ThrowingCopy(const ThrowingCopy& other)
            : value(other.value) {
            if (copies_until_throw-- == 0)
                throw std::runtime_error("copy");
        }

        ThrowingCopy& operator=(const ThrowingCopy&) = default;
        ~ThrowingCopy() = default;

        int value;
        static inline int copies_until_throw = 0;
    };
#endif
}

#if defined(__cpp_exceptions)
BRASA_TRIVIALLY_RELOCATABLE(ThrowingCopy);
#endif

namespace {
    // Without padding, comparing the bytes compares the values.
    static_assert(std::has_unique_object_representations_v<FixedVector<int, 8>>);
    static_assert(std::has_unique_object_representations_v<FixedVector<std::uint8_t, 5>>);
    static_assert(std::has_unique_object_representations_v<FixedVector<std::uint16_t, 3>>);
    static_assert(std::has_unique_object_representations_v<FixedVector<std::uint64_t, 3>>);
    static_assert(std::has_unique_object_representations_v<FixedVector<Block, 3>>);
    static_assert(sizeof(FixedVector<int, 8>) == 36 && sizeof(FixedVector<std::uint8_t, 5>) == 12);

    template<typename T, std::uint32_t N>
    bool same_bytes(const FixedVector<T, N>& left, const FixedVector<T, N>& right) {
        // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the bytes are what is tested.
        return std::memcmp(&left, &right, sizeof(left)) == 0;
    }
}

TEST(FixedVector, RemovedElements_AreZeroed) {
    FixedVector<std::uint64_t, 8> expected;
    expected.append({1, 2});

    FixedVector<std::uint64_t, 8> vector;
    vector.append({9, 1, 9, 2, 9, 9});
    vector.pop_back();
    vector.erase(0);
    vector.erase_swap(3);
    vector.erase_value(9);
    EXPECT_TRUE(same_bytes(vector, expected));

    vector.append({9, 9});
    vector.erase_if([](std::uint64_t value) { return value == 9; });
    EXPECT_TRUE(same_bytes(vector, expected));

    vector.resize(8, 9);
    vector.resize(2);
    EXPECT_TRUE(same_bytes(vector, expected));

    vector.clear();
    EXPECT_TRUE(same_bytes(vector, FixedVector<std::uint64_t, 8>()));
}

#if defined(__cpp_exceptions)
TEST(FixedVector, ThrowingCopy_LeavesUnusedBytesZeroed) {
    using Container = FixedVector<ThrowingCopy, 8>;
    const ThrowingCopy added[] = {ThrowingCopy(7), ThrowingCopy(8), ThrowingCopy(9)};
    Container expected;
    Container vector;
    for (int value = 1; value <= 4; ++value) {
        expected.emplace_back(value);
        vector.emplace_back(value);
    }

    ThrowingCopy::copies_until_throw = 0;
    EXPECT_THROW(vector.push_back(added[0]), std::runtime_error);
    EXPECT_TRUE(same_bytes(vector, expected));

    ThrowingCopy::copies_until_throw = 0;
    EXPECT_THROW(vector.emplace_back(added[0]), std::runtime_error);
    EXPECT_TRUE(same_bytes(vector, expected));

    ThrowingCopy::copies_until_throw = 2;
    EXPECT_THROW(vector.insert(1, added), std::runtime_error);
    EXPECT_TRUE(same_bytes(vector, expected));

    ThrowingCopy::copies_until_throw = 1;
    EXPECT_THROW(vector.append(added), std::runtime_error);
    EXPECT_TRUE(same_bytes(vector, expected));

    ThrowingCopy::copies_until_throw = 2;
    EXPECT_THROW(vector.resize(8, added[0]), std::runtime_error);
    EXPECT_TRUE(same_bytes(vector, expected));
}
#endif

TEST(FixedVector, FullVector_RejectsElements) {
    FixedVector<int, 2> vector;

    EXPECT_TRUE(vector.try_push_back(1));
    EXPECT_TRUE(vector.try_push_back(2));
    EXPECT_FALSE(vector.try_push_back(3));
    EXPECT_EQ(vector.size(), 2u);
    EXPECT_DEATH(vector.push_back(3), "fixed vector is full");
    EXPECT_DEATH(vector.append({3, 4}), "fixed vector is full");
}

TEST(FixedVector, TrivialElements_AreCopiedImplicitly) {
    FixedVector<int, 4> vector;
    vector.append({1, 2, 3});

    const FixedVector<int, 4> copied = vector;

    EXPECT_TRUE(same_bytes(copied, vector));
    EXPECT_EQ(copied[2], 3);
}

TEST(FixedVector, OwningElements_AreMovedAndCopied) {
    FixedVector<Vector<int>, 3> vector;
    vector.emplace_back().append({1, 2});

    FixedVector<Vector<int>, 3> copied = vector.copy();
    FixedVector<Vector<int>, 3> moved = std::move(vector);
    copied[0][0] = 10;

    EXPECT_EQ(moved[0][0], 1);
    EXPECT_EQ(copied[0][1], 2);
}
