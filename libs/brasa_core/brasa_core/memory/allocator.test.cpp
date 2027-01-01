#include <brasa_core/c/allocator.h>
#include <brasa_core/memory/allocator.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

using namespace brasa;

namespace {
    // Serves a fixed number of requests from one block, then fails.
    class LimitedAllocator final : public memory::AllocatorImpl<LimitedAllocator> {
    public:
        explicit LimitedAllocator(int served)
            : m_served(served) {}

        void* do_allocate(std::size_t, std::size_t) noexcept { return serve(); }

        void* do_reallocate(void*, std::size_t, std::size_t, std::size_t) noexcept { return serve(); }

        void do_deallocate(void*, std::size_t, std::size_t) noexcept { ++m_calls; }

        [[nodiscard]] int calls() const { return m_calls; }

    private:
        void* serve() {
            ++m_calls;
            return m_calls <= m_served ? m_block : nullptr;
        }

        alignas(std::max_align_t) std::byte m_block[64] = {};
        int m_served;
        int m_calls = 0;
    };

    bool is_aligned(const void* pointer, std::size_t alignment) {
        return reinterpret_cast<std::uintptr_t>(pointer) % alignment == 0;
    }
}

TEST(Allocator, Default_RespectsAlignmentAcrossGrowth) {
    auto& allocator = memory::default_allocator();
    for (std::size_t alignment = 1; alignment <= 4096; alignment *= 2) {
        auto* bytes = static_cast<unsigned char*>(allocator.allocate(3, alignment));
        ASSERT_TRUE(is_aligned(bytes, alignment)) << alignment;
        std::memcpy(bytes, "abc", 3);

        bytes = static_cast<unsigned char*>(allocator.reallocate(bytes, 3, 10000, alignment));
        ASSERT_TRUE(is_aligned(bytes, alignment)) << alignment;
        EXPECT_EQ(std::memcmp(bytes, "abc", 3), 0);

        bytes = static_cast<unsigned char*>(allocator.reallocate(bytes, 10000, 2, alignment));
        EXPECT_EQ(std::memcmp(bytes, "ab", 2), 0);
        allocator.deallocate(bytes, 2, alignment);
    }
}

TEST(Allocator, ZeroSizeAndNull_NeverReachTheFunctions) {
    LimitedAllocator limited(10);

    EXPECT_EQ(limited.allocate(0, 8), nullptr);
    EXPECT_EQ(limited.reallocate(nullptr, 0, 0, 8), nullptr);
    limited.deallocate(nullptr, 0, 8);
    EXPECT_EQ(limited.calls(), 0);
}

TEST(Allocator, ReallocateToZero_ReleasesBlock) {
    auto& allocator = memory::default_allocator();

    EXPECT_EQ(allocator.reallocate(allocator.allocate(32, 8), 32, 0, 8), nullptr);
}

TEST(Allocator, TryVariants_ReturnNullOnFailure) {
    LimitedAllocator limited(1);
    auto* text = static_cast<char*>(limited.try_allocate(4, 1));
    ASSERT_NE(text, nullptr);
    std::memcpy(text, "abc", 4);

    EXPECT_EQ(limited.try_allocate(16, 8), nullptr);
    EXPECT_EQ(limited.try_reallocate(text, 4, 32, 1), nullptr);
    EXPECT_STREQ(text, "abc");
    limited.deallocate(text, 4, 1);
}

// The address sanitizer aborts on a size it does not support instead of returning null.
#if !defined(BRASA_TEST_ADDRESS_SANITIZER)
TEST(Allocator, DefaultWithHugeSize_ReturnsNull) {
    auto& allocator = memory::default_allocator();

    EXPECT_EQ(allocator.try_allocate(SIZE_MAX - 8, 64), nullptr);
}
#endif

TEST(AllocatorDeathTest, FailedAllocation_ReportsSizeAndAlignment) {
    LimitedAllocator limited(0);

    EXPECT_DEATH((void)limited.allocate(16, 8), "out of memory: allocation failed .size 16, alignment 8.");
    EXPECT_DEATH((void)brasa_allocate(limited.c(), 16, 8), "out of memory: allocation failed .size 16, alignment 8.");
}

#if !defined(NDEBUG)
TEST(AllocatorDeathTest, AlignmentOutsidePowersOfTwo_IsRejected) {
    EXPECT_DEATH((void)memory::default_allocator().allocate(16, 3), "alignment must be a power of two");
}
#endif

TEST(Allocator, NullPointer_SelectsDefault) {
    LimitedAllocator limited(0);

    EXPECT_EQ(&memory::allocator_or_default(nullptr), &memory::default_allocator());
    EXPECT_EQ(&memory::allocator_or_default(&limited), &limited);
}
