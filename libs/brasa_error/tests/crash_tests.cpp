#include <gtest/gtest.h>

#include "error_domains.hpp"

#include <brasa_error/crash.hpp>
#include <brasa_error/fault.hpp>

#include <array>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef ReportEvent
#undef ReportEvent
#endif
#else
#include <signal.h>
#include <unistd.h>
#endif

using namespace brasa;
using namespace brasa::err::testing;

namespace {
    using err::crash::CrashKind;
    using err::crash::CrashReport;

    int g_callbacks = 0;

    const char* kind_name(CrashKind kind) {
        switch (kind) {
            case CrashKind::Abort:
                return "Abort";
            case CrashKind::Terminate:
                return "Terminate";
            case CrashKind::Signal:
                return "Signal";
            case CrashKind::Exception:
                return "Exception";
            case CrashKind::PureCall:
                return "PureCall";
            case CrashKind::InvalidParameter:
                return "InvalidParameter";
        }
        return "?";
    }

    // A second call exits with a code of its own, which the death tests reject.
    void record_crash(const CrashReport& report) {
        if (++g_callbacks > 1)
            std::_Exit(9);

        std::fprintf(
            stderr,
            "callback %s restricted=%d event=%d\n",
            kind_name(report.kind),
            report.restricted ? 1 : 0,
            report.event ? 1 : 0
        );
        std::fflush(stderr);
    }

    bool not_called_twice(int status) {
        return !::testing::ExitedWithCode(9)(status);
    }

    void install_for_test() {
        err::crash::install({.on_crash = record_crash, .suppress_system_dialogs = true});
    }

    // On another thread, so the test framework's own structured exception handler does not take the crash.
    void crash_on_other_thread(void (*crash)()) {
        std::thread(crash).join();
    }

    void write_to_invalid_address() {
        volatile std::uintptr_t address = 0x10;
        *reinterpret_cast<volatile int*>(address) = 1;
    }

#if defined(_WIN32)
    // Unlike std::thread, a raw thread has no noexcept boundary, so the exception reaches the unhandled exception filter.
    DWORD WINAPI throw_on_raw_thread(LPVOID) {
        throw std::runtime_error("boom");
    }

    void throw_without_handler() {
        const HANDLE thread = CreateThread(nullptr, 0, throw_on_raw_thread, nullptr, 0, nullptr);
        WaitForSingleObject(thread, INFINITE);
    }
#endif

    void raise_through_noexcept() noexcept {
        err::raise(ParseCode::invalid);
    }

    void fault_through_noexcept_in_unit() {
        const err::UnitOptions options{.name = "Worker", .contains = err::ContainmentScope::Domain};
        [[maybe_unused]] auto outcome = err::execution_unit(options, [] { raise_through_noexcept(); });
    }

    void guarded_worker() {
        const err::crash::ThreadGuard crash_guard;
        fault_through_noexcept_in_unit();
    }

#if defined(_MSC_VER)
    struct CallsPureVirtual {
        CallsPureVirtual() { call(); }
        virtual ~CallsPureVirtual() = default;
        void call() { pure(); }
        virtual void pure() = 0;
    };

    struct Derived final : CallsPureVirtual {
        void pure() override {}
    };
#endif
}

TEST(Crash, Install_IsReversible) {
    EXPECT_TRUE(err::has_crash_handler());

    err::crash::install({});
    EXPECT_TRUE(err::crash::installed());
    err::crash::uninstall();
    EXPECT_FALSE(err::crash::installed());
}

TEST(Crash, RunMain_ReturnsBodyResultUnderMainContext) {
    std::string path;

    EXPECT_EQ(err::run_main([&] { path = err::context_path().c_str(); return 7; }), 7);
    EXPECT_EQ(err::run_main([] {}), 0);
    EXPECT_EQ(path, "main");
}

TEST(Crash, RunMain_InstallsProcessPolicy) {
    class Silent final : public err::FaultPolicy {
    public:
        [[nodiscard]] err::Resolution resolve(const err::PolicyQuery&) const noexcept override { return {.report = false}; }
    };
    const Silent silent;

    EXPECT_EQ(err::run_main([] { return 0; }, &silent), 0);
    EXPECT_EQ(err::process_policy(), &silent);
    err::set_process_policy(nullptr);
}

TEST(CrashDeathTest, OrderlyAbort_CallsCallbackOnceWithEvent) {
    EXPECT_EXIT(
        {
            install_for_test();
            err::raise(err::Fault(err::FaultKind::Panic, err::fail(ParseCode::invalid)));
        },
        not_called_twice,
        "callback Abort restricted=0 event=1"
    );
}

TEST(CrashDeathTest, InvalidMemoryAccess_CallsRestrictedCallback) {
    EXPECT_EXIT(
        {
            install_for_test();
            crash_on_other_thread(write_to_invalid_address);
        },
        not_called_twice,
        "restricted=1 event=0"
    );
}

TEST(CrashDeathTest, DirectAbort_IsReportedAsSignal) {
    EXPECT_EXIT(
        {
            install_for_test();
            std::abort();
        },
        not_called_twice,
        "callback Signal restricted=1 event=0"
    );
}

TEST(CrashDeathTest, FaultCrossingNoexcept_IsReportedAsSuch) {
    const err::UnitOptions options{.name = "Loader", .contains = err::ContainmentScope::Domain};

    EXPECT_EXIT(
        {
            install_for_test();
            [[maybe_unused]] auto outcome = err::execution_unit(options, [] { raise_through_noexcept(); });
        },
        not_called_twice,
        "a fault crossed a function that cannot throw"
    );
}

TEST(CrashDeathTest, Terminate_CallsCallbackWithEvent) {
    EXPECT_EXIT(
        {
            install_for_test();
            std::terminate();
        },
        not_called_twice,
        "callback Terminate restricted=0 event=1"
    );
}

TEST(CrashDeathTest, ExceptionEscapingRunMain_Panics) {
    EXPECT_EXIT(
        {
            install_for_test();
            [[maybe_unused]] const int result = err::run_main([]() -> int { throw std::runtime_error("boom"); });
        },
        not_called_twice,
        "exception escaped run_main: boom"
    );
}

#if defined(_WIN32)
TEST(CrashDeathTest, UncaughtException_GoesToTerminateWithItsMessage) {
    EXPECT_EXIT(
        {
            install_for_test();
            throw_without_handler();
        },
        not_called_twice,
        "uncaught exception: boom"
    );
}
#endif

#if defined(_MSC_VER)
TEST(CrashDeathTest, PureVirtualCall_CallsRestrictedCallback) {
    EXPECT_EXIT(
        {
            install_for_test();
            const Derived derived;
        },
        not_called_twice,
        "callback PureCall restricted=1"
    );
}

TEST(CrashDeathTest, InvalidCrtParameter_CallsRestrictedCallback) {
    EXPECT_EXIT(
        {
            install_for_test();
            std::FILE* volatile file = nullptr;
            std::fclose(file);
        },
        not_called_twice,
        "callback InvalidParameter restricted=1"
    );
}
#endif

TEST(Crash, ThreadGuard_DoesNothingWithoutInstall) {
    EXPECT_FALSE(err::crash::installed());
    std::thread([] { const err::crash::ThreadGuard crash_guard; }).join();
}

TEST(CrashDeathTest, GuardedThread_ReportsFaultCrossingNoexcept) {
    EXPECT_EXIT(
        {
            install_for_test();
            std::thread(guarded_worker).join();
        },
        not_called_twice,
        "a fault crossed a function that cannot throw"
    );
}

#if defined(_MSC_VER)
// The Microsoft runtime keeps the terminate handler per thread, so an unguarded thread reaches the abort signal instead.
TEST(CrashDeathTest, UnguardedThread_StillNamesFaultInFlight) {
    EXPECT_EXIT(
        {
            install_for_test();
            std::thread(fault_through_noexcept_in_unit).join();
        },
        not_called_twice,
        "fault in flight: Raised raised at "
    );
}
#endif

namespace {
    int free_program() {
        return 7;
    }

    [[maybe_unused]] int forbidden_integrity_argument() {
        std::_Exit(91);
    }

    class ForbiddenIntegritySink final : public err::ReportSink {
    public:
        void write(const err::ReportEvent&) noexcept override { std::_Exit(92); }
    };
}

TEST(Crash, RunMain_AcceptsFunctionReferences) {
    const auto result = err::run_main(free_program);

    EXPECT_EQ(result, 7);
}

TEST(CrashDeathTest, Integrity_SkipsMessageArgumentsAndSinks) {
    EXPECT_EXIT(
        {
            install_for_test();
            const auto sink = std::make_shared<ForbiddenIntegritySink>();
            const auto registration = err::add_report_sink(sink);
            ERR_ASSERT_INTEGRITY(false, "{}", forbidden_integrity_argument());
        },
        not_called_twice,
        "callback Abort restricted=1 event=0"
    );
}

TEST(CrashDeathTest, IntegrityFault_UsesRestrictedCallback) {
    EXPECT_EXIT(
        {
            install_for_test();
            err::raise(err::Fault(err::FaultKind::Integrity, err::fail(ParseCode::invalid)));
        },
        not_called_twice,
        "callback Abort restricted=1 event=0"
    );
}

TEST(CrashDeathTest, Uninstall_RejectsDifferentThread) {
    EXPECT_EXIT(
        {
            install_for_test();
            std::thread([] {
                std::set_terminate([] { std::_Exit(43); });
                err::crash::uninstall();
            }).join();
        },
        ::testing::ExitedWithCode(43),
        ""
    );
}

TEST(CrashDeathTest, Uninstall_RejectsLiveThreadGuards) {
    EXPECT_EXIT(
        {
            install_for_test();
            const err::crash::ThreadGuard guard;
            err::crash::uninstall();
        },
        not_called_twice,
        "callback Terminate"
    );
}

#if defined(_WIN32)
TEST(Crash, ThreadGuard_RestoresPreviousTerminateHandler) {
    bool replaced = false;
    bool restored = false;
    err::crash::install({});

    std::thread worker([&] {
        const auto inherited = std::set_terminate([] { std::abort(); });
        const auto previous = std::get_terminate();
        {
            const err::crash::ThreadGuard guard;
            replaced = std::get_terminate() != previous;
        }
        restored = std::get_terminate() == previous;
        std::set_terminate(inherited);
    });
    worker.join();
    err::crash::uninstall();

    EXPECT_TRUE(replaced);
    EXPECT_TRUE(restored);
}
#else
namespace {
    volatile sig_atomic_t g_previous_calls = 0;
    volatile sig_atomic_t g_previous_first_blocked = -1;
    volatile sig_atomic_t g_previous_second_blocked = -1;
    volatile sig_atomic_t g_previous_first_extra_blocked = -1;
    volatile sig_atomic_t g_previous_second_extra_blocked = -1;
    volatile sig_atomic_t g_signal_callback_calls = 0;
    volatile sig_atomic_t g_expect_reset = 0;
    volatile sig_atomic_t g_reset_default_during_handler = -1;

    void count_signal_callback(const CrashReport&) {
        g_signal_callback_calls = g_signal_callback_calls + 1;
    }

    void inspect_previous_signal(int signal) {
        sigset_t current{};
        const int queried = sigprocmask(SIG_SETMASK, nullptr, &current);
        const int blocked = queried == 0 ? sigismember(&current, signal) : -1;
        const int extra_blocked = queried == 0 ? sigismember(&current, SIGUSR1) : -1;
        g_previous_calls = g_previous_calls + 1;
        if (g_previous_calls == 1) {
            g_previous_first_blocked = blocked;
            g_previous_first_extra_blocked = extra_blocked;
        } else {
            g_previous_second_blocked = blocked;
            g_previous_second_extra_blocked = extra_blocked;
        }
        if (g_expect_reset != 0) {
            struct sigaction action{};
            g_reset_default_during_handler = sigaction(signal, nullptr, &action) == 0 && action.sa_handler == SIG_DFL ? 1 : 0;
        }
    }

    void exercise_previous_signal(int flags, bool mask_signal, bool expected_blocked) {
        g_previous_calls = 0;
        g_previous_first_blocked = -1;
        g_previous_second_blocked = -1;
        g_previous_first_extra_blocked = -1;
        g_previous_second_extra_blocked = -1;
        g_signal_callback_calls = 0;

        sigset_t signal_set{};
        sigemptyset(&signal_set);
        sigaddset(&signal_set, SIGABRT);
        sigaddset(&signal_set, SIGUSR1);
        if (sigprocmask(SIG_UNBLOCK, &signal_set, nullptr) != 0)
            _exit(51);

        struct sigaction action{};
        action.sa_handler = inspect_previous_signal;
        action.sa_flags = flags;
        sigemptyset(&action.sa_mask);
        sigaddset(&action.sa_mask, SIGUSR1);
        if (mask_signal)
            sigaddset(&action.sa_mask, SIGABRT);
        if (sigaction(SIGABRT, &action, nullptr) != 0)
            _exit(52);

        err::crash::install({.on_crash = count_signal_callback});
        if (std::raise(SIGABRT) != 0)
            _exit(53);

        sigset_t after{};
        if (sigprocmask(SIG_SETMASK, nullptr, &after) != 0 || sigismember(&after, SIGABRT) != 0
            || sigismember(&after, SIGUSR1) != 0)
            _exit(54);
        if (g_signal_callback_calls != 1 || g_previous_calls != 1 || g_previous_first_blocked != expected_blocked
            || g_previous_first_extra_blocked != 1)
            _exit(55);

        if (std::raise(SIGABRT) != 0)
            _exit(56);
        if (sigprocmask(SIG_SETMASK, nullptr, &after) != 0 || sigismember(&after, SIGABRT) != 0
            || sigismember(&after, SIGUSR1) != 0)
            _exit(57);
        _exit(g_signal_callback_calls == 1 && g_previous_calls == 2 && g_previous_second_blocked == expected_blocked
                && g_previous_second_extra_blocked == 1
            ? 0
            : 58);
    }
}

TEST(Crash, Uninstall_RestoresInstallingThreadsAlternateStack) {
    alignas(16) std::array<std::byte, 128 * 1024> memory{};
    stack_t original{};
    stack_t custom{};
    custom.ss_sp = memory.data();
    custom.ss_size = memory.size();
    ASSERT_EQ(sigaltstack(&custom, &original), 0);
    err::crash::install({});

    err::crash::uninstall();

    stack_t restored{};
    const int queried = sigaltstack(nullptr, &restored);
    const int cleaned = sigaltstack(&original, nullptr);
    EXPECT_EQ(queried, 0);
    EXPECT_EQ(cleaned, 0);
    EXPECT_EQ(restored.ss_sp, custom.ss_sp);
    EXPECT_EQ(restored.ss_size, custom.ss_size);
}

TEST(CrashDeathTest, Signal_PreservesPreviousSiginfoAndContext) {
    EXPECT_EXIT(
        {
            struct sigaction action{};
            action.sa_flags = SA_SIGINFO;
            action.sa_sigaction = [](int signal, siginfo_t* info, void* context) {
                std::_Exit(info && info->si_signo == signal && context ? 44 : 45);
            };
            sigemptyset(&action.sa_mask);
            sigaction(SIGABRT, &action, nullptr);
            install_for_test();
            std::raise(SIGABRT);
        },
        ::testing::ExitedWithCode(44),
        "callback Signal restricted=1 event=0"
    );
}

TEST(CrashDeathTest, Signal_CallsPreviousHandlerAfterCallback) {
    EXPECT_EXIT(
        {
            std::signal(SIGABRT, [](int) { std::_Exit(42); });
            install_for_test();
            std::raise(SIGABRT);
        },
        ::testing::ExitedWithCode(42),
        "callback Signal restricted=1 event=0"
    );
}

TEST(CrashDeathTest, Signal_ReturningPreviousHandlerRunsOnSecondDelivery) {
    EXPECT_EXIT(exercise_previous_signal(0, false, true), ::testing::ExitedWithCode(0), "\\[crash\\].*abort");
}

TEST(CrashDeathTest, Signal_NodeferUnblocksDuringPreviousHandler) {
    EXPECT_EXIT(exercise_previous_signal(SA_NODEFER, false, false), ::testing::ExitedWithCode(0), "\\[crash\\].*abort");
}

TEST(CrashDeathTest, Signal_NodeferHonorsPreviousSignalMask) {
    EXPECT_EXIT(exercise_previous_signal(SA_NODEFER, true, true), ::testing::ExitedWithCode(0), "\\[crash\\].*abort");
}

TEST(CrashDeathTest, Signal_ResetHandRestoresDefaultBeforePreviousHandler) {
    EXPECT_EXIT(
        {
            g_previous_calls = 0;
            g_signal_callback_calls = 0;
            g_expect_reset = 1;
            g_reset_default_during_handler = -1;
            struct sigaction action{};
            action.sa_handler = inspect_previous_signal;
            action.sa_flags = static_cast<decltype(action.sa_flags)>(SA_RESETHAND);
            sigemptyset(&action.sa_mask);
            if (sigaction(SIGABRT, &action, nullptr) != 0)
                _exit(61);
            err::crash::install({.on_crash = count_signal_callback});
            if (std::raise(SIGABRT) != 0)
                _exit(62);
            struct sigaction current{};
            if (sigaction(SIGABRT, nullptr, &current) != 0 || current.sa_handler != SIG_DFL || g_previous_calls != 1
                || g_signal_callback_calls != 1 || g_reset_default_during_handler != 1)
                _exit(63);
            std::raise(SIGABRT);
            _exit(64);
        },
        ::testing::KilledBySignal(SIGABRT),
        "\\[crash\\].*abort"
    );
}
#endif
