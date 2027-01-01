#include <brasa_core/callback.hpp>
#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/function_ref.hpp>
#include <brasa_core/memory/counting_allocator.hpp>
#include <brasa_core/type/relocatable.hpp>

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>

using namespace brasa;

namespace {
    // Same members as a callback declared by a C header.
    extern "C" {
    struct CCallback {
        int (*invoke)(int value, void* context);
        void* context;
        void (*destroy)(void* context);
    };
    }

    static_assert(sizeof(Callback<int(int)>) == sizeof(CCallback));
    static_assert(std::is_standard_layout_v<Callback<int(int)>>);
    static_assert(std::is_same_v<decltype(Callback<int(int)>::Parts::invoke), decltype(CCallback::invoke)>);
    static_assert(is_trivially_relocatable_v<Callback<void()>>);
    static_assert(is_zero_constructible_v<Callback<void()>>);
    static_assert(!std::is_copy_constructible_v<Callback<void()>>);

    int twice(int value) {
        return 2 * value;
    }

    struct Context {
        int offset = 0;
        int destroyed = 0;
    };

    int add_offset(int value, void* context) {
        return value + static_cast<Context*>(context)->offset;
    }

    void count_destroy(void* context) {
        ++static_cast<Context*>(context)->destroyed;
    }
}

TEST(Callback, Empty_HoldsNothing) {
    const Callback<void()> callback;

    EXPECT_FALSE(callback);
}

TEST(Callback, Parts_AreCalledAndDestroyedOnce) {
    Context context{.offset = 10};
    {
        Callback<int(int)> source(add_offset, &context, count_destroy);
        const Callback<int(int)> target = std::move(source);

        // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): the state after the move is what is tested.
        EXPECT_FALSE(source);
        EXPECT_EQ(target(5), 15);
        EXPECT_EQ(context.destroyed, 0);
    }

    EXPECT_EQ(context.destroyed, 1);
}

TEST(Callback, MoveAssignment_DestroysThePreviousContext) {
    Context first;
    Context second{.offset = 2};
    Callback<int(int)> target(add_offset, &first, count_destroy);

    target = Callback<int(int)>(add_offset, &second, count_destroy);

    EXPECT_EQ(first.destroyed, 1);
    EXPECT_EQ(second.destroyed, 0);
    EXPECT_EQ(target(1), 3);
}

TEST(Callback, SelfMoveAssignment_KeepsTheContext) {
    Context context{.offset = 1};
    Callback<int(int)> callback(add_offset, &context, count_destroy);
    Callback<int(int)>& same = callback;

    callback = std::move(same);

    EXPECT_EQ(context.destroyed, 0);
    EXPECT_EQ(callback(1), 2);
}

TEST(Callback, Release_LeavesDestructionToTheCaller) {
    Context context{.offset = 3};
    Callback<int(int)>::Parts parts;
    {
        Callback<int(int)> callback(add_offset, &context, count_destroy);
        parts = callback.release();
        EXPECT_FALSE(callback);
    }

    EXPECT_EQ(context.destroyed, 0);
    EXPECT_EQ(parts.invoke(4, parts.context), 7);
    parts.destroy(parts.context);
    EXPECT_EQ(context.destroyed, 1);
}

TEST(CallbackFrom, SmallCallables_DoNotAllocate) {
    memory::CountingAllocator allocator;
    int calls = 0;

    const auto function = Callback<int(int)>::from(twice, &allocator);
    const auto empty = Callback<int(int)>::from([](int value) { return value + 1; }, &allocator);
    const auto by_reference = Callback<void()>::from([&calls] { ++calls; }, &allocator);
    const auto by_value = Callback<int(int)>::from([small = std::uint8_t{3}](int value) { return value + small; }, &allocator);
    by_reference();
    by_reference();

    EXPECT_EQ(function(4), 8);
    EXPECT_EQ(empty(4), 5);
    EXPECT_EQ(by_value(4), 7);
    EXPECT_EQ(calls, 2);
    EXPECT_EQ(allocator.live_allocations(), 0u);
}

TEST(CallbackFrom, LargeCapture_UsesTheAllocatorAndIsFreed) {
    memory::CountingAllocator allocator;
    {
        auto source = Callback<std::int64_t()>::from(
            [a = std::int64_t{1}, b = std::int64_t{2}, c = std::int64_t{3}] { return a + b + c; },
            &allocator
        );
        EXPECT_EQ(allocator.live_allocations(), 1u);

        const auto target = std::move(source);
        EXPECT_EQ(allocator.live_allocations(), 1u);
        EXPECT_EQ(target(), 6);
    }

    EXPECT_EQ(allocator.live_allocations(), 0u);
}

TEST(CallbackFrom, MutableLambda_KeepsItsStateBetweenCalls) {
    memory::CountingAllocator allocator;
    const auto next = Callback<int()>::from([count = 0]() mutable { return ++count; }, &allocator);

    next();
    next();

    EXPECT_EQ(next(), 3);
}

TEST(CallbackFrom, MoveOnlyCapture_IsDestroyedWithTheCallback) {
    const auto shared = std::make_shared<int>(5);
    {
        auto owner = std::make_unique<std::shared_ptr<int>>(shared);
        const auto callback = Callback<int()>::from([owner = std::move(owner)] { return **owner; });
        EXPECT_EQ(callback(), 5);
        EXPECT_EQ(shared.use_count(), 2);
    }

    EXPECT_EQ(shared.use_count(), 1);
}

TEST(CallbackFrom, CallOperator_DoesNotDependOnTheSize) {
    struct Small {
        int operator()() { return 1; }
        int operator()() const { return 2; }
    };

    struct Large : Small {
        void* padding[2] = {};
    };

    EXPECT_EQ(Callback<int()>::from(Small{})(), 2);
    EXPECT_EQ(Callback<int()>::from(Large{})(), 2);
}

TEST(CallbackFrom, Lvalue_IsCopied) {
    auto counter = [count = 0]() mutable { return ++count; };
    const auto callback = Callback<int()>::from(counter);

    callback();
    callback();

    EXPECT_EQ(counter(), 1);
}

TEST(Callback, CStruct_HasTheSameLayout) {
    Callback<int(int)> callback = Callback<int(int)>::from(twice);

    const auto c = std::bit_cast<CCallback>(callback.release());

    EXPECT_EQ(c.invoke(6, c.context), 12);
    EXPECT_EQ(c.destroy, nullptr);
}

TEST(Callback, FunctionRef_RefersToACallback) {
    const auto callback = Callback<int(int)>::from(twice);
    const FunctionRef<int(int)> reference = callback;

    EXPECT_EQ(reference(5), 10);
}

#if defined(__cpp_exceptions)
TEST(CallbackFrom, ThrowingCopy_FreesTheBlock) {
    struct ThrowsOnCopy {
        ThrowsOnCopy() = default;
        ThrowsOnCopy(const ThrowsOnCopy&) { throw 1; }

        void operator()() const {}
    };

    memory::CountingAllocator allocator;
    const ThrowsOnCopy callable;

    EXPECT_THROW((void)Callback<void()>::from(callable, &allocator), int);
    EXPECT_EQ(allocator.live_allocations(), 0u);
}
#endif

#if !defined(NDEBUG)
TEST(CallbackDeathTest, Preconditions_AreReported) {
    const Callback<void()> empty;
    int (*null_function)(int) = nullptr;
    int (*null_invoke)(int, void*) = nullptr;

    EXPECT_DEATH(empty(), "Callback is empty");
    EXPECT_DEATH((void)Callback<int(int)>::from(null_function), "Callback of a null function");
    EXPECT_DEATH(Callback<int(int)>{null_invoke}, "Callback of a null function");
}
#endif
