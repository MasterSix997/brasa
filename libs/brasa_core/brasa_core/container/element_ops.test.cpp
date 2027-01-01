#include <brasa_core/c/vector.h>
#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/unique.hpp>
#include <brasa_core/vector.hpp>

#include <gtest/gtest.h>

#include <cstdint>

using namespace brasa;

namespace {
    struct Plain {
        int first;
        float* second;
    };

    struct WithMemberPointer {
        int Plain::* member;
    };

    struct WithDefault {
        int value = 5;
    };

    struct WithoutDefault {
        explicit WithoutDefault(int number)
            : value(number) {}

        int value;
    };

    constexpr std::uint32_t ALL_FLAGS = BRASA_ELEMENT_ZERO_CONSTRUCT | BRASA_ELEMENT_NO_DESTRUCTOR | BRASA_ELEMENT_BITWISE_COPY;

    static_assert(element_ops<int>().flags == ALL_FLAGS && element_ops<Plain*>().flags == ALL_FLAGS);
    static_assert(element_ops<Plain>().size == sizeof(Plain) && element_ops<Plain>().alignment == alignof(Plain));
    static_assert(element_ops<int>().construct == nullptr && element_ops<int>().destroy == nullptr);
    static_assert(element_ops<WithDefault>().flags == (BRASA_ELEMENT_NO_DESTRUCTOR | BRASA_ELEMENT_BITWISE_COPY));
    static_assert(element_ops<WithoutDefault>().construct == nullptr);
    static_assert(element_ops<Vector<int>>().flags == BRASA_ELEMENT_ZERO_CONSTRUCT);
    static_assert(element_ops<Unique<int>>().copy == nullptr);
    static_assert(!is_zero_constructible_v<int Plain::*>);
}

TEST(ElementOps, MemberPointer_IsConstructedByTheType) {
    // A null pointer to member can have non-zero bytes, so filling the element with zeros would not be the same.
    // The expected value is not `nullptr` because MSVC wrongly produces zero bytes for `WithMemberPointer()`.
    const brasa_element_ops_t& ops = element_ops<WithMemberPointer>();
    brasa_vector_t vector = {};
    const void* const element = brasa_vector_push(&vector, &ops);

    ASSERT_NE(element, nullptr);
    EXPECT_EQ(static_cast<const WithMemberPointer*>(element)->member, WithMemberPointer().member);
    brasa_vector_reset(&vector, &ops);
}

TEST(ElementOps, Functions_RunTheTypeOperations) {
    const brasa_element_ops_t& ops = element_ops<WithDefault>();
    WithDefault values[2] = {{1}, {2}};
    ops.construct(values, 2, ops.context);

    EXPECT_EQ(values[0].value, 5);
    EXPECT_EQ(values[1].value, 5);
}
