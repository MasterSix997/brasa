#include <brasa_error/crash.hpp>

#include <array>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <exception>
#include <execinfo.h>
#include <signal.h>
#include <string_view>
#include <system_error>

namespace {
    std::atomic<bool> g_fail_stack{false};
    std::atomic<int> g_fail_action_signal{0};
    std::atomic<bool> g_forbid_unwind{false};
    constexpr std::array SIGNALS{SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};
    constexpr unsigned int RELEVANT_FLAGS = SA_SIGINFO | SA_ONSTACK | SA_RESTART | SA_NODEFER | SA_RESETHAND;

    void previous_handler(int) {}

    void previous_info_handler(int, siginfo_t*, void*) {}

    bool same_mask(const sigset_t& before, const sigset_t& after) {
        for (int signal = 1; signal < NSIG; ++signal) {
            const int expected = sigismember(&before, signal);
            if (expected >= 0 && sigismember(&after, signal) != expected)
                return false;
        }
        return true;
    }

    bool same_action(const struct sigaction& before, const struct sigaction& after) {
        if ((static_cast<unsigned int>(before.sa_flags) & RELEVANT_FLAGS)
                != (static_cast<unsigned int>(after.sa_flags) & RELEVANT_FLAGS)
            || !same_mask(before.sa_mask, after.sa_mask))
            return false;
        if ((before.sa_flags & SA_SIGINFO) != 0)
            return before.sa_sigaction == after.sa_sigaction;
        return before.sa_handler == after.sa_handler;
    }

    bool capture_actions(std::array<struct sigaction, SIGNALS.size()>& actions) {
        for (std::size_t index = 0; index < SIGNALS.size(); ++index) {
            if (sigaction(SIGNALS[index], nullptr, &actions[index]) != 0)
                return false;
        }
        return true;
    }

    template<typename Function>
    Function next_function(const char* name) noexcept {
        // SAFETY: POSIX dlsym returns the named function address for conversion to its matching signature.
        auto function = reinterpret_cast<Function>(dlsym(RTLD_NEXT, name));
        if (!function)
            std::_Exit(90);

        return function;
    }
}

extern "C" __attribute__((visibility("default"))) int sigaltstack(const stack_t* stack, stack_t* previous) noexcept {
    if (stack && g_fail_stack.exchange(false)) {
        errno = ENOMEM;
        return -1;
    }
    using Function = int (*)(const stack_t*, stack_t*);
    static const auto original = next_function<Function>("sigaltstack");
    return original(stack, previous);
}

extern "C" __attribute__((visibility("default"))) int sigaction(
    int signal,
    const struct sigaction* action,
    struct sigaction* previous
) noexcept {
    if (action && signal == g_fail_action_signal.load() && g_fail_action_signal.exchange(0) != 0) {
        errno = EIO;
        return -1;
    }
    using Function = int (*)(int, const struct sigaction*, struct sigaction*);
    static const auto original = next_function<Function>("sigaction");
    return original(signal, action, previous);
}

extern "C" __attribute__((visibility("default"))) int backtrace(void** frames, int size) noexcept {
    if (g_forbid_unwind.load())
        std::_Exit(23);

    using Function = int (*)(void**, int);
    static const auto original = next_function<Function>("backtrace");
    return original(frames, size);
}

int main(int argc, char** argv) {
    const std::string_view mode = argc > 1 ? argv[1] : "stack";
    if (mode == "signal") {
        brasa::err::crash::install({.on_crash = [](const brasa::err::crash::CrashReport& report) {
            std::_Exit(report.restricted && report.frames.size() <= 1 ? 0 : 24);
        }});
        g_forbid_unwind.store(true);
        std::raise(SIGABRT);
        return 25;
    }

    if (mode == "uninstall" || mode == "attach") {
        brasa::err::crash::install({});
        std::set_terminate([] { std::_Exit(brasa::err::crash::installed() ? 0 : 26); });
        if (mode == "uninstall") {
            g_fail_action_signal.store(SIGABRT);
            brasa::err::crash::uninstall();
        } else {
            g_fail_stack.store(true);
            const brasa::err::crash::ThreadGuard guard;
        }
        return 27;
    }

    for (std::size_t index = 0; index < SIGNALS.size(); ++index) {
        struct sigaction action{};
        if (index % 2 == 0) {
            action.sa_handler = previous_handler;
            action.sa_flags = SA_RESTART;
        } else {
            action.sa_sigaction = previous_info_handler;
            action.sa_flags = SA_SIGINFO | SA_NODEFER;
        }
        sigemptyset(&action.sa_mask);
        sigaddset(&action.sa_mask, index % 2 == 0 ? SIGUSR1 : SIGUSR2);
        if (sigaction(SIGNALS[index], &action, nullptr) != 0)
            return 2;
    }

    stack_t before{};
    std::array<struct sigaction, SIGNALS.size()> previous{};
    if (sigaltstack(nullptr, &before) != 0 || !capture_actions(previous))
        return 2;

    const bool stack_failure = mode == "stack";
    g_fail_stack.store(stack_failure);
    g_fail_action_signal.store(stack_failure ? 0 : SIGABRT);
    bool caught = false;
    try {
        brasa::err::crash::install({});
    } catch (const std::system_error& error) {
        caught = error.code().value() == (stack_failure ? ENOMEM : EIO);
    }
    stack_t after{};
    std::array<struct sigaction, SIGNALS.size()> restored{};
    if (sigaltstack(nullptr, &after) != 0 || !capture_actions(restored))
        return 3;

    const bool same_stack = before.ss_flags == after.ss_flags
        && ((before.ss_flags & SS_DISABLE) != 0 || (before.ss_sp == after.ss_sp && before.ss_size == after.ss_size));
    bool same_actions = true;
    for (std::size_t index = 0; index < SIGNALS.size(); ++index)
        same_actions = same_actions && same_action(previous[index], restored[index]);
    if (!caught || brasa::err::crash::installed() || !same_stack || !same_actions)
        return 4;

    brasa::err::crash::install({});
    brasa::err::crash::uninstall();
    return brasa::err::crash::installed() ? 5 : 0;
}
