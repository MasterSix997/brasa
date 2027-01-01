#include <gtest/gtest.h>

#include "error_domains.hpp"

#include <brasa_error/fault.hpp>

#include <source_location>
#include <stdexcept>
#include <string>

using namespace brasa;
using namespace brasa::err::testing;

namespace {
    struct CountsDestruction {
        int* destroyed;
        ~CountsDestruction() { ++*destroyed; }
    };

    struct RaisesOnDestruction {
        ~RaisesOnDestruction() { err::raise(ParseCode::invalid); }
    };

    err::Fault invariant_fault() {
        return err::Fault(err::FaultKind::Invariant, err::fail(ParseCode::invalid));
    }
}

TEST(Unit, BodyWithoutFault_IsNotFaulted) {
    bool ran = false;

    const auto outcome = err::execution_unit({.name = "Quiet"}, [&] { ran = true; });

    EXPECT_TRUE(ran);
    EXPECT_FALSE(outcome.faulted());
    EXPECT_EQ(outcome.fault(), nullptr);
}

TEST(Unit, RaisedFault_IsContainedAndStopsBody) {
    bool after_raise = false;

    // Volatile keeps the line after the raise reachable for the compiler, so it does not warn about dead code.
    volatile bool raise_now = true;
    const auto outcome = err::execution_unit({.name = "Loader"}, [&] {
        if (raise_now)
            err::raise(ParseCode::invalid, "line {}", 3);

        after_raise = true;
    });

    EXPECT_FALSE(after_raise);
    ASSERT_TRUE(outcome.faulted());
    EXPECT_EQ(outcome.fault()->kind(), err::FaultKind::Raised);
    EXPECT_EQ(outcome.fault()->error().message(), "line 3");
}

TEST(Unit, Unwind_RunsDestructors) {
    int destroyed = 0;

    const auto outcome = err::execution_unit({.name = "Loader"}, [&] {
        CountsDestruction guard{&destroyed};
        err::raise(ParseCode::invalid);
    });

    EXPECT_TRUE(outcome.faulted());
    EXPECT_EQ(destroyed, 1);
}

TEST(Unit, UnitFault_IsContainedByInnermostUnit) {
    bool inner_faulted = false;

    const auto outer = err::execution_unit({.name = "Outer", .contains = err::ContainmentScope::Domain}, [&] {
        const auto inner = err::execution_unit({.name = "Inner"}, [] { err::raise(ParseCode::invalid); });
        inner_faulted = inner.faulted();
    });

    EXPECT_TRUE(inner_faulted);
    EXPECT_FALSE(outer.faulted());
}

TEST(Unit, DomainFault_PassesThroughUnitScopedUnit) {
    bool after_inner = false;

    const auto outer = err::execution_unit({.name = "Outer", .contains = err::ContainmentScope::Domain}, [&] {
        [[maybe_unused]] const auto inner = err::execution_unit({.name = "Inner"}, [] { err::raise(invariant_fault()); });
        after_inner = true;
    });

    EXPECT_FALSE(after_inner);
    ASSERT_TRUE(outer.faulted());
    EXPECT_EQ(outer.fault()->kind(), err::FaultKind::Invariant);
}

TEST(Unit, Reraise_WithLargerScopeReachesOuterUnit) {
    const auto outer = err::execution_unit({.name = "Outer", .contains = err::ContainmentScope::Domain}, [] {
        auto inner = err::execution_unit({.name = "Inner"}, [] { err::raise(ParseCode::invalid); });
        if (err::Fault* fault = inner.fault())
            err::raise(std::move(*fault), err::ContainmentScope::Domain);
    });

    ASSERT_TRUE(outer.faulted());
    EXPECT_EQ(outer.fault()->min_scope(), err::ContainmentScope::Domain);
    EXPECT_EQ(outer.fault()->error().as<ParseCode>(), ParseCode::invalid);
}

TEST(Unit, FailedUnwrap_RaisesUnhandledErrorAtCallSite) {
    std::uint32_t line = 0;

    const auto outcome = err::execution_unit({.name = "Loader"}, [&] {
        FileResult result(err::fail(FileCode::missing));
        line = std::source_location::current().line() + 1;
        [[maybe_unused]] const int value = std::move(result).unwrap();
    });

    ASSERT_TRUE(outcome.faulted());
    EXPECT_EQ(outcome.fault()->kind(), err::FaultKind::UnhandledError);
    EXPECT_EQ(outcome.fault()->raised_at().line(), line);
    EXPECT_EQ(outcome.fault()->error().as<FileCode>(), FileCode::missing);
}

TEST(Unit, FailedExpect_KeepsNoteOnError) {
    const auto outcome = err::execution_unit({.name = "Loader"}, [] {
        err::Status<FileCode> status(err::fail(FileCode::missing));
        std::move(status).expect("config is bundled");
    });

    ASSERT_TRUE(outcome.faulted());
    const auto fields = outcome.fault()->error().fields();
    ASSERT_EQ(fields.size(), 1u);
    EXPECT_EQ(fields[0].key, "expect");
    EXPECT_EQ(fields[0].value, "config is bundled");
}

TEST(Unit, OtherExceptions_PassThrough) {
    EXPECT_THROW({
            [[maybe_unused]] auto outcome = err::execution_unit({.name = "Loader"}, [] {
                throw std::runtime_error("io");
            });
        },
        std::runtime_error
    );
    EXPECT_EQ(err::context_path(), "");
}

TEST(Unit, Body_SeesUnitInContextPath) {
    std::string path;

    [[maybe_unused]] const auto outcome = err::execution_unit({.name = "Script:player.lua"}, [&] {
        err::ContextScope scope("Update");
        path = err::context_path().c_str();
    });

    EXPECT_EQ(path, "Script:player.lua > Update");
}

TEST(Unit, Raise_ReportsResolutionToStderr) {
    ::testing::internal::CaptureStderr();
    [[maybe_unused]] const auto outcome = err::execution_unit({.name = "Loader"}, [] { err::raise(ParseCode::invalid); });
    const std::string text = ::testing::internal::GetCapturedStderr();

    EXPECT_TRUE(text.starts_with("[fault] Raised at ")) << text;
    EXPECT_NE(text.find("\n  context: Loader\n  resolution: required Unit, contained by Loader\n"), std::string::npos) << text;
}

TEST(Unit, SwallowedFault_IsReportedWhenUnitReturns) {
    ::testing::internal::CaptureStderr();
    const auto outcome = err::execution_unit({.name = "Loader"}, [] {
        try {
            err::raise(ParseCode::invalid);
        } catch (...) {
        }
    });
    const std::string text = ::testing::internal::GetCapturedStderr();

    EXPECT_FALSE(outcome.faulted());
    EXPECT_NE(text.find("[fault] swallowed Raised raised at "), std::string::npos) << text;
    EXPECT_NE(text.find("noticed when unit Loader returned"), std::string::npos) << text;
}

TEST(Unit, Guard_ReturnsBodyValue) {
    auto result = err::guard({.name = "Parse"}, [] { return 42; });

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), 42);
}

TEST(Unit, Guard_TurnsFaultIntoError) {
    auto result = err::guard({.name = "Parse"}, []() -> int { err::raise(ParseCode::invalid); });

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code_name(), "Raised");
    EXPECT_EQ(result.error().cause_domain(), err::domain_id<ParseCode>());
}

TEST(Unit, Guard_VoidBodyReturnsStatus) {
    err::Status<err::FaultKind> status = err::guard({.name = "Parse"}, [] { err::raise(ParseCode::invalid); });

    EXPECT_FALSE(status.has_value());
}

TEST(UnitDeathTest, RaiseWithoutUnit_Aborts) {
    EXPECT_DEATH(err::raise(ParseCode::invalid), "no execution unit contains it");
}

TEST(UnitDeathTest, DomainFaultInUnitScopedUnit_Aborts) {
    EXPECT_DEATH({
            [[maybe_unused]] auto outcome = err::execution_unit({.name = "Inner"}, [] {
                err::raise(invariant_fault());
            });
        },
        "required Domain, aborting: no execution unit contains it"
    );
}

TEST(UnitDeathTest, Panic_AbortsInsideUnit) {
    const err::UnitOptions outer{.name = "Outer", .contains = err::ContainmentScope::Domain};

    EXPECT_DEATH({
            [[maybe_unused]] auto outcome = err::execution_unit(outer, [] {
                err::panic("out of {}", "memory");
            });
        },
        "FaultCode::Panic: out of memory"
    );
}

TEST(UnitDeathTest, RaiseDuringUnwind_Aborts) {
    EXPECT_DEATH({
            [[maybe_unused]] auto outcome = err::execution_unit({.name = "Loader"}, [] {
                RaisesOnDestruction raises;
                throw std::runtime_error("io");
            });
        },
        "raised while another exception was unwinding"
    );
}

namespace {
    int g_free_function_calls = 0;

    void count_free_function() {
        ++g_free_function_calls;
    }
}

TEST(Unit, ExecutionUnit_AcceptsFunctionReferences) {
    g_free_function_calls = 0;

    const auto outcome = err::execution_unit({.name = "Function"}, count_free_function);

    EXPECT_FALSE(outcome.faulted());
    EXPECT_EQ(g_free_function_calls, 1);
}

TEST(Unit, Guard_AcceptsFunctionReferences) {
    g_free_function_calls = 0;

    const auto result = err::guard({.name = "Function"}, count_free_function);

    EXPECT_TRUE(result.has_value());
    EXPECT_EQ(g_free_function_calls, 1);
}
