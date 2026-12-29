#include <gtest/gtest.h>

// Disable precondition checks here so the tests cover the unchecked path even in debug builds.
#undef NDEBUG
#define NDEBUG
#include <brasa_core/failure.hpp>

namespace {
    bool count_and_reject(int& calls) {
        ++calls;
        return false;
    }

    // Its `operator&&` is an ordinary call, which evaluates both operands instead of short-circuiting.
    struct OverloadedAnd {
        explicit operator bool() const { return false; }
        [[maybe_unused]] friend bool operator&&(bool, const OverloadedAnd&) { return false; }
    };

    OverloadedAnd count_and_overload(int& calls) {
        ++calls;
        return {};
    }

    constexpr int unchecked_half(int value) {
        BRASA_PRECONDITION(value % 2 == 0, "value is odd");
        return value / 2;
    }

    static_assert(unchecked_half(3) == 1);
}

TEST(FailureRelease, DisabledPrecondition_DoesNotEvaluateCondition) {
    int calls = 0;
    BRASA_PRECONDITION(count_and_reject(calls), "never evaluated");

    EXPECT_EQ(calls, 0);
}

TEST(FailureRelease, DisabledPrecondition_IgnoresOverloadedAnd) {
    int calls = 0;
    BRASA_PRECONDITION(count_and_overload(calls), "never evaluated");

    EXPECT_EQ(calls, 0);
}
