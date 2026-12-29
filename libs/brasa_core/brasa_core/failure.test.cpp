#include <gtest/gtest.h>

// Enable precondition checks in this translation unit so the death tests exercise `fail()` in every build.
#undef NDEBUG
#include <brasa_core/failure.hpp>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace {
    constexpr int checked_half(int value) {
        BRASA_PRECONDITION(value % 2 == 0, "value is odd");
        return value / 2;
    }

    static_assert(checked_half(8) == 4);

    void print_and_return(const brasa::FailureInfo& info, void* context) {
        // SAFETY: the test installs a live, null-terminated character array as `context`.
        std::fprintf(
            stderr,
            "%s: kind %d, %s, line %s, size %zu, alignment %zu",
            static_cast<const char*>(context),
            static_cast<int>(info.kind),
            info.message,
            info.line != 0 ? "known" : "unknown",
            info.size,
            info.alignment
        );
    }

    void fail_again(const brasa::FailureInfo&, void*) {
        brasa::fail({.message = "raised by the handler"});
    }

    void exit_with_context(const brasa::FailureInfo&, void* context) {
        // SAFETY: the test keeps the exit code alive at `context` until the handler reads it.
        std::_Exit(*static_cast<const int*>(context));
    }

    void ignore(const brasa::FailureInfo&, void*) {}
}

TEST(FailureDeathTest, DefaultHandler_ReportsPreconditionAndAborts) {
    EXPECT_DEATH(checked_half(3), "brasa: precondition failed: value is odd\n +at .*failure.test.cpp:");
}

TEST(FailureDeathTest, DefaultHandler_ReportsOutOfMemoryAndAborts) {
    EXPECT_DEATH(
        brasa::fail({.kind = brasa::FailureKind::OutOfMemory, .message = "vector growth", .size = 64, .alignment = 16}),
        "brasa: out of memory: vector growth .size 64, alignment 16."
    );
}

TEST(FailureDeathTest, DefaultHandler_AcceptsMissingText) {
    EXPECT_DEATH(brasa::fail({}), "brasa: precondition failed: no message");
}

TEST(FailureDeathTest, InstalledHandler_ReceivesFailureAndAbortsAfterReturning) {
    char context[] = "custom";
    EXPECT_DEATH(
        {
            brasa::set_failure_hook({print_and_return, context});
            checked_half(3);
        },
        "custom: kind 1, value is odd, line known, size 0, alignment 0"
    );
}

TEST(FailureDeathTest, InstalledHandler_MayEndTheProcess) {
    int code = 7;
    EXPECT_EXIT(
        {
            brasa::set_failure_hook({exit_with_context, &code});
            checked_half(3);
        },
        testing::ExitedWithCode(7),
        ""
    );
}

TEST(FailureDeathTest, FailureInsideHandler_GoesToDefaultHandler) {
    EXPECT_DEATH(
        {
            brasa::set_failure_hook({fail_again, nullptr});
            checked_half(3);
        },
        "brasa: precondition failed: raised by the handler"
    );
}

TEST(Failure, SetHook_ReturnsReplacedHook) {
    int context = 0;
    const brasa::FailureHook initial = brasa::set_failure_hook({ignore, &context});
    const brasa::FailureHook installed = brasa::set_failure_hook(initial);

    EXPECT_EQ(initial.handler, nullptr);
    EXPECT_EQ(installed.handler, ignore);
    EXPECT_EQ(installed.context, &context);
}

TEST(Failure, ConcurrentSetHook_KeepsHandlerAndContextTogether) {
    int first = 0;
    int second = 0;
    const brasa::FailureHook initial = brasa::set_failure_hook({ignore, &first});
    std::atomic<bool> mixed = false;

    const auto swap_hooks = [&] {
        for (int i = 0; i < 20'000; ++i) {
            const bool even = i % 2 == 0;
            const brasa::FailureHook next = even ? brasa::FailureHook{ignore, &first} : brasa::FailureHook{fail_again, &second};
            const brasa::FailureHook previous = brasa::set_failure_hook(next);
            const void* expected = previous.handler == ignore ? &first : &second;
            if (previous.context != expected)
                mixed = true;
        }
    };
    std::thread other(swap_hooks);
    swap_hooks();
    other.join();
    brasa::set_failure_hook(initial);

    EXPECT_FALSE(mixed);
}

TEST(Failure, PassingPrecondition_EvaluatesConditionOnce) {
    int calls = 0;
    BRASA_PRECONDITION(++calls == 1, "evaluated once");

    EXPECT_EQ(calls, 1);
}
