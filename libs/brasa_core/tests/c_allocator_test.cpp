#include <brasa_core/c/allocator.h>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/unique.hpp>

#include <gtest/gtest.h>

extern "C" brasa_allocator_t brasa_test_c_allocator(int* live_blocks);
extern "C" int brasa_test_round_trip(const brasa_allocator_t* allocator);

TEST(CAllocator, NullAllocator_UsesDefault) {
    EXPECT_NE(brasa_default_allocator(), nullptr);
    EXPECT_EQ(brasa_test_round_trip(nullptr), 1);
}

TEST(CAllocator, CFunctions_ServeCAndCpp) {
    int live_blocks = 0;
    brasa_allocator_t functions = brasa_test_c_allocator(&live_blocks);
    EXPECT_EQ(brasa_test_round_trip(&functions), 1);

    {
        const auto owner = brasa::make_unique_in<int>(brasa::memory::Allocator::from_c(&functions), 7);
        EXPECT_EQ(*owner, 7);
        EXPECT_EQ(live_blocks, 1);
    }

    EXPECT_EQ(live_blocks, 0);
}
