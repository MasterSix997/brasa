#include "platform.hpp"
#include <brasa_core/string_view.hpp>
#include <brasa_error/fault/detail/transport.hpp>

#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdlib>
#include <pthread.h>
#if defined(__linux__)
#include <ucontext.h>
#endif
#include <unistd.h>

namespace brasa::err::crash::detail {
    namespace {
        constexpr int SIGNALS[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};
        constexpr std::size_t SIGNAL_COUNT = sizeof(SIGNALS) / sizeof(SIGNALS[0]);
        struct sigaction g_previous[SIGNAL_COUNT];
        stack_t g_previous_stack;
        alignas(16) char g_alternate_stack[64 * 1024];

        StringView signal_description(int signal) noexcept {
            switch (signal) {
            case SIGSEGV: return "segmentation fault";
            case SIGBUS: return "bus error";
            case SIGFPE: return "floating point exception";
            case SIGILL: return "illegal instruction";
            case SIGABRT: return "abort";
            default: return "fatal signal";
            }
        }

        std::uintptr_t instruction_pointer([[maybe_unused]] void* context) noexcept {
#if defined(__linux__) && defined(__x86_64__)
            // SAFETY: SA_SIGINFO supplies the live ucontext_t for this signal delivery.
            const auto* state = static_cast<const ucontext_t*>(context);
            return static_cast<std::uintptr_t>(state->uc_mcontext.gregs[REG_RIP]);
#elif defined(__linux__) && defined(__aarch64__)
            const auto* state = static_cast<const ucontext_t*>(context);
            return static_cast<std::uintptr_t>(state->uc_mcontext.pc);
#else
            return 0;
#endif
        }

        void on_signal(int signal, siginfo_t* info, void* context) {
            hard_crash(CrashKind::Signal, signal_description(signal), signal, 0, instruction_pointer(context));
            std::size_t index = 0;
            while (index < SIGNAL_COUNT && SIGNALS[index] != signal)
                ++index;

            if (index == SIGNAL_COUNT)
                _exit(128 + signal);

            const auto previous = g_previous[index];
            if (sigaction(signal, &previous, nullptr) != 0)
                _exit(128 + signal);

            if (previous.sa_handler == SIG_IGN)
                return;

            if (previous.sa_handler == SIG_DFL) {
                ::raise(signal);
                return;
            }
            if ((previous.sa_flags & SA_RESETHAND) != 0) {
                struct sigaction action{};
                action.sa_handler = SIG_DFL;
                sigemptyset(&action.sa_mask);
                if (sigaction(signal, &action, nullptr) != 0)
                    _exit(128 + signal);
            }
            sigset_t saved;
            if (sigprocmask(SIG_BLOCK, &previous.sa_mask, &saved) != 0)
                _exit(128 + signal);

            if ((previous.sa_flags & SA_NODEFER) != 0 && sigismember(&previous.sa_mask, signal) == 0) {
                sigset_t current;
                sigemptyset(&current);
                sigaddset(&current, signal);
                if (sigprocmask(SIG_UNBLOCK, &current, nullptr) != 0)
                    _exit(128 + signal);
            }
            if ((previous.sa_flags & SA_SIGINFO) != 0)
                previous.sa_sigaction(signal, info, context);
            else
                previous.sa_handler(signal);

            if (sigprocmask(SIG_SETMASK, &saved, nullptr) != 0)
                _exit(128 + signal);
        }

        struct ThreadStack {
            stack_t previous;
            pthread_t owner;
            alignas(16) char memory[64 * 1024];
        };
    }

    std::error_code platform_install(const CrashOptions&) noexcept {
        stack_t stack{};
        stack.ss_sp = g_alternate_stack;
        stack.ss_size = sizeof(g_alternate_stack);
        if (sigaltstack(&stack, &g_previous_stack) != 0)
            return {errno, std::generic_category()};

        struct sigaction action{};
        action.sa_sigaction = on_signal;
        action.sa_flags = SA_SIGINFO | SA_ONSTACK;
        sigemptyset(&action.sa_mask);
        for (std::size_t i = 0; i < SIGNAL_COUNT; ++i) {
            if (sigaction(SIGNALS[i], &action, &g_previous[i]) == 0)
                continue;

            const int error = errno;
            while (i != 0) {
                --i;
                if (sigaction(SIGNALS[i], &g_previous[i], nullptr) != 0)
                    std::abort();
            }
            if (sigaltstack(&g_previous_stack, nullptr) != 0)
                std::abort();

            return {error, std::generic_category()};
        }
        return {};
    }

    std::error_code platform_uninstall() noexcept {
        for (std::size_t i = 0; i < SIGNAL_COUNT; ++i) {
            if (sigaction(SIGNALS[i], &g_previous[i], nullptr) != 0)
                return {errno, std::generic_category()};
        }
        if (sigaltstack(&g_previous_stack, nullptr) != 0)
            return {errno, std::generic_category()};

        return {};
    }

    void* platform_attach_thread() noexcept {
        // SAFETY: ThreadStack is an implicit-lifetime aggregate and malloc supplies its required storage.
        auto* state = static_cast<ThreadStack*>(std::malloc(sizeof(ThreadStack)));
        if (!state)
            return nullptr;

        state->owner = pthread_self();
        stack_t stack{};
        stack.ss_sp = state->memory;
        stack.ss_size = sizeof(state->memory);
        if (sigaltstack(&stack, &state->previous) != 0) {
            std::free(state);
            return nullptr;
        }
        return state;
    }

    std::error_code platform_detach_thread(void* state) noexcept {
        // SAFETY: state is the live ThreadStack returned by platform_attach_thread.
        auto* stack = static_cast<ThreadStack*>(state);
        if (!pthread_equal(stack->owner, pthread_self()))
            return std::make_error_code(std::errc::operation_not_permitted);

        if (sigaltstack(&stack->previous, nullptr) != 0)
            return {errno, std::generic_category()};

        std::free(stack);
        return {};
    }

    void write_raw(StringView text) noexcept {
        err::detail::write_restricted(text);
    }
}
