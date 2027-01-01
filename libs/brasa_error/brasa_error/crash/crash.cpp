#include "crash.hpp"

#include <brasa_core/optional.hpp>
#include <brasa_core/span.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/crash/detail/platform.hpp>
#include <brasa_error/crash/run_main.hpp>
#include <brasa_error/fault/context.hpp>
#include <brasa_error/fault/detail/transport.hpp>
#include <brasa_error/fault/raise.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <mutex>
#include <system_error>
#include <thread>

namespace brasa::err::crash::detail {
    namespace {
        constexpr std::size_t MAX_FRAMES = 32;

        std::atomic<void (*)(const CrashReport&)> g_callback{nullptr};
        std::atomic<bool> g_installed{false};
        std::atomic<bool> g_crashing{false};
        std::terminate_handler g_previous_terminate = nullptr;
        std::mutex g_lifecycle_mutex;
        std::thread::id g_install_thread;
        std::size_t g_guards = 0;
        static_assert(std::atomic<bool>::is_always_lock_free);
        static_assert(std::atomic<decltype(CrashOptions::on_crash)>::is_always_lock_free);

        // Reserved up front, so a hard crash formats and captures without allocating.
        std::uintptr_t g_frames[MAX_FRAMES];
        char g_text[4096];

        class FixedText {
        public:
            void add(StringView text) noexcept {
                for (const char c : text) {
                    if (m_size == sizeof(g_text))
                        return;

                    g_text[m_size++] = c;
                }
            }

            void add_hex(std::uint64_t value) noexcept {
                char digits[16];
                std::size_t count = 0;
                do {
                    digits[count++] = "0123456789abcdef"[value & 0xf];
                    value >>= 4;
                } while (value != 0);

                add("0x");
                while (count > 0)
                    add(StringView(&digits[--count], 1));
            }

            void add_number(std::uint64_t value) noexcept {
                char digits[20];
                std::size_t count = 0;
                do {
                    digits[count++] = static_cast<char>('0' + value % 10);
                    value /= 10;
                } while (value != 0);

                while (count > 0)
                    add(StringView(&digits[--count], 1));
            }

            [[nodiscard]] StringView view() const noexcept { return StringView(g_text, m_size); }

        private:
            std::uint32_t m_size = 0;
        };

        // Only the first crash of the process is handled. Later ones, such as the SIGABRT of an orderly abort, are skipped.
        bool begin_crash() noexcept {
            return !g_crashing.exchange(true, std::memory_order_acq_rel);
        }

        void deliver(const CrashReport& report) noexcept {
            if (const auto callback = g_callback.load(std::memory_order_acquire))
                callback(report);
        }

        void on_orderly_abort(const ReportEvent& event) noexcept {
            if (!begin_crash())
                return;

            CrashReport report;
            report.kind = CrashKind::Abort;
            report.event = &event;
            report.frames = event.frames;
            report.description = "fault that no unit may contain";
            deliver(report);
        }

        [[noreturn]] void on_terminate() noexcept {
            if (begin_crash()) {
                const err::Fault* fault = nullptr;
                String note("std::terminate was called");
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
                if (const std::exception_ptr current = std::current_exception()) {
                    try {
                        std::rethrow_exception(current);
                    } catch (const err::detail::FaultSignal& signal) {
                        fault = signal.fault.get();
                    } catch (const std::exception& exception) {
                        note.assign("uncaught exception: ");
                        note += exception.what();
                    } catch (...) {
                        note.assign("uncaught exception of unknown type");
                    }
                }
#endif
                const Optional<err::detail::InFlightFault> in_flight = err::detail::fault_in_flight();
                if (fault || in_flight)
                    note.assign("a fault crossed a function that cannot throw before reaching its unit");

                const String context = context_path();
                ReportEvent event;
                event.kind = ReportKind::Abort;
                event.note = note;
                event.context = context;
                event.thread = std::this_thread::get_id();
                if (fault) {
                    event.error = fault->error();
                    event.fault = fault->kind();
                    event.required = fault->min_scope();
                    event.site = Origin::from(fault->raised_at());
                    event.frames = fault->raw_frames();
                } else if (in_flight) {
                    event.fault = in_flight->kind;
                    event.site = Origin::from(in_flight->raised_at);
                }

                const auto count = static_cast<std::uint32_t>(event.frames.empty() ? err::detail::capture_frames(g_frames, 1) : 0);
                if (count > 0)
                    event.frames = Span<const std::uintptr_t>(g_frames, count);

                err::detail::dispatch(event);

                CrashReport report;
                report.kind = CrashKind::Terminate;
                report.event = &event;
                report.frames = event.frames;
                if (in_flight) {
                    report.unwinding_fault = in_flight->kind;
                    report.unwinding_fault_site = in_flight->raised_at;
                }
                report.description = "std::terminate";
                deliver(report);
            }
            std::abort();
        }
    }

    void set_terminate_handler_on_this_thread() noexcept {
        std::set_terminate(on_terminate);
    }

    void hard_crash(
        CrashKind kind,
        StringView description,
        int signal,
        std::uint32_t exception_code,
        std::uintptr_t instruction
    ) noexcept {
        if (!begin_crash())
            return;

        const std::uint32_t count = instruction != 0 ? 1 : 0;
        if (count != 0)
            g_frames[0] = instruction;

        FixedText text;
        text.add("[crash] ");
        text.add(description);
        if (signal != 0) {
            text.add(" (signal ");
            text.add_number(static_cast<std::uint64_t>(signal));
            text.add(")");
        }
        if (exception_code != 0) {
            text.add(" (code ");
            text.add_hex(exception_code);
            text.add(")");
        }

#if defined(_WIN32)
        const Optional<err::detail::InFlightFault> in_flight = err::detail::fault_in_flight();
#else
        // A signal on a thread that never used this module must not trigger dynamic TLS allocation.
        const Optional<err::detail::InFlightFault> in_flight;
#endif
        if (in_flight) {
            text.add("\n  fault in flight: ");
            text.add(domain_info<FaultKind>().code_name(static_cast<std::uint32_t>(in_flight->kind)));
            text.add(" raised at ");
            text.add(in_flight->raised_at.file_name());
            text.add(":");
            text.add_number(in_flight->raised_at.line());
        }
        for (std::uint32_t i = 0; i < count; ++i) {
            text.add("\n  #");
            text.add_number(i);
            text.add(" ");
            text.add_hex(g_frames[i]);
        }
        text.add("\n");
        write_raw(text.view());

        CrashReport report;
        report.kind = kind;
        report.restricted = true;
        report.signal = signal;
        report.exception_code = exception_code;
        report.frames = Span<const std::uintptr_t>(g_frames, count);
        report.description = description;
        if (in_flight) {
            report.unwinding_fault = in_flight->kind;
            report.unwinding_fault_site = in_flight->raised_at;
        }
        deliver(report);
    }
}

namespace brasa::err::crash {
    void install(const CrashOptions& options) {
        const std::lock_guard lock(detail::g_lifecycle_mutex);
        if (detail::g_installed.load(std::memory_order_acquire)) {
            detail::g_callback.store(options.on_crash, std::memory_order_release);
            return;
        }
        if (const auto error = detail::platform_install(options)) {
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
            throw std::system_error(error, "installing crash handlers");
#else
            err::detail::write_restricted("brasa::err: failed to install crash handlers\n");
            std::abort();
#endif
        }
        detail::g_previous_terminate = std::set_terminate(detail::on_terminate);
        detail::g_callback.store(options.on_crash, std::memory_order_release);
        detail::g_install_thread = std::this_thread::get_id();
        err::detail::set_abort_hook(detail::on_orderly_abort);
        err::detail::set_integrity_hook([]() noexcept { detail::hard_crash(CrashKind::Abort, "integrity failure", 0, 0); });
        detail::g_installed.store(true, std::memory_order_release);
    }

    void uninstall() noexcept {
        std::unique_lock lock(detail::g_lifecycle_mutex);
        if (!detail::g_installed.load(std::memory_order_acquire))
            return;

        if (detail::g_install_thread != std::this_thread::get_id() || detail::g_guards != 0) {
            lock.unlock();
            std::terminate();
        }

        if (detail::platform_uninstall()) {
            lock.unlock();
            std::terminate();
        }

        err::detail::set_abort_hook(nullptr);
        err::detail::set_integrity_hook(nullptr);
        std::set_terminate(detail::g_previous_terminate);
        detail::g_callback.store(nullptr, std::memory_order_release);
        detail::g_installed.store(false, std::memory_order_release);
    }

    bool installed() noexcept {
        return detail::g_installed.load(std::memory_order_acquire);
    }

    ThreadGuard::ThreadGuard() noexcept {
        std::unique_lock lock(detail::g_lifecycle_mutex);
        if (installed()) {
            m_state = detail::platform_attach_thread();
            if (!m_state) {
                lock.unlock();
                std::terminate();
            }

            ++detail::g_guards;
        }
    }

    ThreadGuard::~ThreadGuard() {
        if (!m_state)
            return;

        std::unique_lock lock(detail::g_lifecycle_mutex);
        if (detail::platform_detach_thread(m_state)) {
            lock.unlock();
            std::terminate();
        }
        --detail::g_guards;
    }
}

namespace brasa::err {
    bool has_crash_handler() noexcept {
        return true;
    }
}

namespace brasa::err::detail {
    int run_main(int (*body)(void*), void* state, const FaultPolicy* policy) {
        if (policy)
            set_process_policy(policy);

        const ContextScope scope("main");
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
        try {
            return body(state);
        } catch (const FaultSignal&) {
            throw;
        } catch (const std::exception& exception) {
            panic("exception escaped run_main: {}", exception.what());
        } catch (...) {
            panic("exception of unknown type escaped run_main");
        }
#else
        return body(state);
#endif
    }
}
