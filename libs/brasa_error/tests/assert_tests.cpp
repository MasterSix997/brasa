#include <gtest/gtest.h>

#include "fault_fixtures.hpp"

#include <string>

using namespace brasa;
using namespace brasa::err::testing;

namespace {
    enum class State : std::uint8_t { idle, running };

    int counted(int& calls, int value) {
        ++calls;
        return value;
    }

    int state_code(State state) {
        switch (state) {
            case State::idle:
                return 0;
            case State::running:
                return 1;
        }
        ERR_ASSERT_UNREACHABLE("unknown state {}", static_cast<int>(state));
    }

    err::UnitOutcome in_domain_unit(void (*body)()) {
        return err::execution_unit({.name = "Asserts", .contains = err::ContainmentScope::Domain}, body);
    }
}

TEST(Assert, PassingCondition_DoesNothing) {
    const auto outcome = err::execution_unit({.name = "Asserts"}, [] {
        const int index = 1;
        const int count = 3;
        ERR_ASSERT_PRECONDITION(index < count);
        ERR_ASSERT_POSTCONDITION(index < count, "index {} of {}", index, count);
        ERR_ASSERT_INVARIANT(count > 0);
        ERR_ASSERT_INTEGRITY(count == 3);
        ERR_ASSERT_DEBUG(index >= 0);
    });

    EXPECT_FALSE(outcome.faulted());
    EXPECT_FALSE(outcome.contaminated());
}

TEST(Assert, FailedPrecondition_RaisesWithConditionField) {
    const RecordReports reports;

    const auto outcome = err::execution_unit({.name = "Asserts"}, [] {
        const int index = 5;
        const int count = 3;
        ERR_ASSERT_PRECONDITION(index < count, "index {} of {}", index, count);
    });

    ASSERT_TRUE(outcome.faulted());
    const err::Fault& fault = *outcome.fault();
    EXPECT_EQ(fault.kind(), err::FaultKind::Precondition);
    EXPECT_EQ(fault.error().as<err::AssertCode>(), err::AssertCode::Failed);
    EXPECT_EQ(fault.error().message(), "index 5 of 3");
    ASSERT_EQ(fault.error().fields().size(), 1u);
    EXPECT_EQ(fault.error().fields()[0].key, "condition");
    EXPECT_EQ(fault.error().fields()[0].value, "index < count");
}

TEST(Assert, EachMacro_RaisesItsKind) {
    const RecordReports reports;

    EXPECT_EQ(in_domain_unit([] { ERR_ASSERT_POSTCONDITION(false); }).fault()->kind(), err::FaultKind::Postcondition);
    EXPECT_EQ(in_domain_unit([] { ERR_ASSERT_INVARIANT(false); }).fault()->kind(), err::FaultKind::Invariant);
    EXPECT_EQ(in_domain_unit([] { ERR_ASSERT_UNREACHABLE(); }).fault()->kind(), err::FaultKind::Unreachable);
}

TEST(Assert, Condition_IsEvaluatedOnce) {
    const RecordReports reports;
    int calls = 0;

    [[maybe_unused]] const auto passing = err::execution_unit({.name = "Pass"}, [&] { ERR_ASSERT_PRECONDITION(counted(calls, 1) == 1); });
    [[maybe_unused]] const auto failing = err::execution_unit({.name = "Fail"}, [&] { ERR_ASSERT_PRECONDITION(counted(calls, 1) == 2); });

    EXPECT_EQ(calls, 2);
}

TEST(Assert, MessageArguments_AreEvaluatedOnlyOnFailure) {
    const RecordReports reports;
    int calls = 0;

    [[maybe_unused]] const auto passing =
        err::execution_unit({.name = "Asserts"}, [&] { ERR_ASSERT_PRECONDITION(true, "value {}", counted(calls, 1)); });
    EXPECT_EQ(calls, 0);

    [[maybe_unused]] const auto failing =
        err::execution_unit({.name = "Asserts"}, [&] { ERR_ASSERT_PRECONDITION(false, "value {}", counted(calls, 1)); });
    EXPECT_EQ(calls, 1);
}

TEST(Assert, Unreachable_EndsExhaustiveSwitch) {
    const RecordReports reports;

    const auto outcome = in_domain_unit([] { [[maybe_unused]] const int code = state_code(static_cast<State>(7)); });

    ASSERT_TRUE(outcome.faulted());
    EXPECT_EQ(outcome.fault()->error().as<err::AssertCode>(), err::AssertCode::Unreachable);
    EXPECT_EQ(outcome.fault()->error().message(), "unknown state 7");
    EXPECT_TRUE(outcome.fault()->error().fields().empty());
    EXPECT_EQ(state_code(State::running), 1);
}

TEST(Assert, Debug_FollowsNdebugOfTheCallSite) {
    const RecordReports reports;
    int calls = 0;

    const auto outcome = err::execution_unit({.name = "Asserts"}, [&] { ERR_ASSERT_DEBUG(counted(calls, 1) == 2); });

#if defined(NDEBUG)
    EXPECT_FALSE(outcome.faulted());
    EXPECT_EQ(calls, 0);
#else
    ASSERT_TRUE(outcome.faulted());
    EXPECT_EQ(outcome.fault()->kind(), err::FaultKind::DebugCheck);
    EXPECT_EQ(calls, 1);
#endif
}

TEST(AssertDeathTest, Integrity_AbortsInsideDomainUnit) {
    EXPECT_DEATH({
            [[maybe_unused]] auto outcome = in_domain_unit([] {
                ERR_ASSERT_INTEGRITY(false, "heap corrupt");
            });
        },
        "Integrity: false"
    );
}
