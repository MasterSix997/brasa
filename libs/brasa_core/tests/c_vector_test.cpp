#include <brasa_core/c/vector.h>
#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/vector.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

extern "C" brasa_vector_t brasa_test_c_numbers(int count);

using namespace brasa;

static_assert(std::is_standard_layout_v<Vector<int>>);
static_assert(sizeof(Vector<int>) == sizeof(brasa_vector_t) && alignof(Vector<int>) == alignof(brasa_vector_t));

namespace {
    // `Vector<int>` has a destructor and is copied by a function, so it exercises the callbacks.
    const brasa_element_ops_t& OPS = element_ops<Vector<int>>();

    Vector<int>& inner(void* element) {
        return *static_cast<Vector<int>*>(element);
    }

    class CVector : public testing::Test {
    protected:
        void SetUp() override {
            m_outer.allocator = m_allocator.c();
            for (int index = 0; index < 5; ++index) {
                void* const element = brasa_vector_push(&m_outer, &OPS);
                ASSERT_NE(element, nullptr);
                inner(element).push_back(index);
            }
        }

        void TearDown() override {
            brasa_vector_reset(&m_outer, &OPS);
            EXPECT_EQ(m_allocator.live_allocations(), 0u);
        }

        [[nodiscard]] int value(std::uint32_t index) const { return static_cast<const Vector<int>*>(m_outer.data)[index][0]; }

        memory::CountingAllocator m_allocator;
        brasa_vector_t m_outer = {};
    };
}

TEST(CVectorInterop, VectorFilledInC_BelongsToCpp) {
    brasa_vector_t raw = brasa_test_c_numbers(20);
    const Vector<int> numbers = std::move(Vector<int>::from_raw(raw));

    ASSERT_EQ(numbers.size(), 20u);
    EXPECT_EQ(numbers[19], 19);
    EXPECT_EQ(raw.data, nullptr);
}

TEST_F(CVector, InsertAndErase_KeepOrder) {
    void* const inserted = brasa_vector_insert(&m_outer, 1, &OPS);
    ASSERT_NE(inserted, nullptr);
    EXPECT_TRUE(inner(inserted).empty());
    inner(inserted).push_back(100);
    EXPECT_EQ(m_outer.count, 6u);
    EXPECT_EQ(value(0), 0);
    EXPECT_EQ(value(1), 100);
    EXPECT_EQ(value(5), 4);

    brasa_vector_erase(&m_outer, 0, 2, &OPS);
    EXPECT_EQ(value(0), 1);
    brasa_vector_erase_swap(&m_outer, 0, &OPS);
    EXPECT_EQ(value(0), 4);
    brasa_vector_pop(&m_outer, &OPS);
    EXPECT_EQ(m_outer.count, 2u);
}

TEST_F(CVector, Resize_ConstructsAndDestroys) {
    ASSERT_TRUE(brasa_vector_resize(&m_outer, 9, &OPS));
    EXPECT_TRUE(static_cast<Vector<int>*>(m_outer.data)[8].empty());
    ASSERT_TRUE(brasa_vector_resize(&m_outer, 1, &OPS));
    EXPECT_EQ(m_outer.count, 1u);
    EXPECT_EQ(value(0), 0);
}

TEST_F(CVector, Copy_ReplacesTheDestination) {
    brasa_vector_t destination = {};
    inner(brasa_vector_push(&destination, &OPS)).push_back(77);

    ASSERT_TRUE(brasa_vector_copy(&destination, &m_outer, &OPS));
    ASSERT_TRUE(brasa_vector_copy(&m_outer, &m_outer, &OPS));

    ASSERT_EQ(destination.count, 5u);
    EXPECT_EQ(static_cast<Vector<int>*>(destination.data)[4][0], 4);
    EXPECT_NE(static_cast<Vector<int>*>(destination.data)[4].data(), static_cast<Vector<int>*>(m_outer.data)[4].data());
    brasa_vector_reset(&destination, &OPS);
}

TEST_F(CVector, FailedAllocation_ReturnsAnErrorAndChangesNothing) {
    struct Refusing final : memory::AllocatorImpl<Refusing> {
        static void* do_allocate(std::size_t, std::size_t) noexcept { return nullptr; }

        static void* do_reallocate(void*, std::size_t, std::size_t, std::size_t) noexcept { return nullptr; }

        static void do_deallocate(void*, std::size_t, std::size_t) noexcept {}
    };

    Refusing refusing;
    brasa_vector_t empty = {};
    empty.allocator = refusing.c();

    EXPECT_EQ(brasa_vector_push(&empty, &OPS), nullptr);
    EXPECT_EQ(brasa_vector_insert(&empty, 0, &OPS), nullptr);
    EXPECT_FALSE(brasa_vector_reserve(&empty, 1, &OPS));
    EXPECT_FALSE(brasa_vector_resize(&empty, 3, &OPS));
    EXPECT_FALSE(brasa_vector_copy(&empty, &m_outer, &OPS));
    EXPECT_EQ(empty.count, 0u);
    EXPECT_EQ(empty.capacity, 0u);
}

TEST_F(CVector, ReserveAndClear_KeepCapacity) {
    ASSERT_TRUE(brasa_vector_reserve(&m_outer, 40, &OPS));
    brasa_vector_clear(&m_outer, &OPS);

    EXPECT_EQ(m_outer.capacity, 40u);
    EXPECT_EQ(m_outer.count, 0u);
}
