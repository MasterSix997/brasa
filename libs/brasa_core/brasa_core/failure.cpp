#include <brasa_core/failure.hpp>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace brasa {
    namespace {
        // The lock keeps the handler and its context together, so a handler never receives the context of another hook.
        // It is released before the handler is called, so the handler can also set a hook.
        class HookSlot {
        public:
            [[nodiscard]] FailureHook load() noexcept {
                lock();
                const FailureHook hook = m_hook;
                unlock();
                return hook;
            }

            [[nodiscard]] FailureHook exchange(FailureHook hook) noexcept {
                lock();
                const FailureHook previous = m_hook;
                m_hook = hook;
                unlock();
                return previous;
            }

        private:
            void lock() noexcept {
                while (m_locked.test_and_set(std::memory_order_acquire))
                    m_locked.wait(true, std::memory_order_relaxed);
            }

            void unlock() noexcept {
                m_locked.clear(std::memory_order_release);
                m_locked.notify_one();
            }

            std::atomic_flag m_locked;
            FailureHook m_hook;
        };

        constinit HookSlot g_hook;
        constinit thread_local bool t_failing = false;

        void report_to_stderr(const FailureInfo& info) noexcept {
            const char* message = info.message != nullptr ? info.message : "no message";
            if (info.kind == FailureKind::OutOfMemory)
                std::fprintf(stderr, "brasa: out of memory: %s (size %zu, alignment %zu)", message, info.size, info.alignment);
            else
                std::fprintf(stderr, "brasa: precondition failed: %s", message);

            if (info.file != nullptr)
                std::fprintf(stderr, "\n    at %s:%lu", info.file, static_cast<unsigned long>(info.line));

            std::fputc('\n', stderr);
            std::fflush(stderr);
        }
    }

    FailureHook set_failure_hook(FailureHook hook) noexcept {
        return g_hook.exchange(hook);
    }

    void fail(const FailureInfo& info) noexcept {
        const FailureHook hook = t_failing ? FailureHook{} : g_hook.load();
        t_failing = true;
        if (hook.handler != nullptr)
            hook.handler(info, hook.context);
        else
            report_to_stderr(info);

        std::abort();
    }

    void detail::fail_precondition(const char* message, const char* file, std::uint32_t line) noexcept {
        fail({.kind = FailureKind::Precondition, .message = message, .file = file, .line = line});
    }
}
