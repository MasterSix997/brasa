#include <brasa_core/function_ref.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <type_traits>

using namespace brasa;

namespace {
    struct Counter {
        int count = 0;

        int operator()(int step) { return count += step; }
    };

    struct Node {
        int value = 0;
    };

    static_assert(sizeof(FunctionRef<void()>) == 2 * sizeof(void*));
    static_assert(std::is_trivially_copyable_v<FunctionRef<void()>>);
    static_assert(!std::is_default_constructible_v<FunctionRef<void()>>);
    static_assert(std::is_convertible_v<int (*)(int), FunctionRef<long long(int)>>);
    static_assert(std::is_convertible_v<Counter&, FunctionRef<void(int)>>, "any result is accepted for void");
    static_assert(!std::is_convertible_v<const Counter&, FunctionRef<int(int)>>, "the call operator is not const");
    static_assert(!std::is_convertible_v<Counter&, FunctionRef<Node(int)>>);
    static_assert(!std::is_convertible_v<Counter&, FunctionRef<int(Node)>>);
    static_assert(!std::is_convertible_v<Node (*)(), FunctionRef<const Node&()>>, "the reference would refer to a temporary");
    static_assert(!std::is_convertible_v<int& (*)(), FunctionRef<const long long&()>>, "the reference would refer to a temporary");
    static_assert(std::is_convertible_v<Node& (*)(), FunctionRef<const Node&()>>);
    static_assert(!std::is_convertible_v<int Node::*, FunctionRef<int(Node&)>>);

    int twice(int value) {
        return 2 * value;
    }

    int apply(FunctionRef<int(int)> function, int value) {
        return function(value);
    }
}

TEST(FunctionRef, Lambda_IsCalledWithItsCaptures) {
    EXPECT_EQ(apply([offset = 10](int value) { return value + offset; }, 5), 15);
}

TEST(FunctionRef, Function_IsCalledByNameAndByPointer) {
    EXPECT_EQ(apply(twice, 4), 8);
    EXPECT_EQ(apply(&twice, 4), 8);
}

TEST(FunctionRef, FunctionPointer_IsCopied) {
    int (*pointer)(int) = twice;
    const FunctionRef<int(int)> reference = pointer;

    pointer = nullptr;

    EXPECT_EQ(reference(3), 6);
}

TEST(FunctionRef, Object_IsReferredToAndNotCopied) {
    Counter counter;
    const FunctionRef<int(int)> reference = counter;
    const FunctionRef<int(int)> copy = reference;

    reference(2);
    copy(3);

    EXPECT_EQ(counter.count, 5);
}

TEST(FunctionRef, Arguments_KeepTheirCategory) {
    int changed = 0;
    const auto take = [](std::unique_ptr<int> owner, int& target) { target = *owner; };
    const FunctionRef<void(std::unique_ptr<int>, int&)> reference = take;

    reference(std::make_unique<int>(7), changed);

    EXPECT_EQ(changed, 7);
}

TEST(FunctionRef, Result_CanBeAReference) {
    Node node;
    const auto get = [&node]() -> Node& { return node; };
    const FunctionRef<Node&()> reference = get;

    reference().value = 9;

    EXPECT_EQ(node.value, 9);
}

#if !defined(NDEBUG)
TEST(FunctionRefDeathTest, NullFunction_IsReported) {
    int (*pointer)(int) = nullptr;

    EXPECT_DEATH(apply(pointer, 1), "FunctionRef of a null function");
}
#endif
