#pragma once

/**
 * @file crash.hpp
 * @brief Installs optional process-boundary handlers for orderly termination and hard crashes.
 *
 * An orderly death is an ordinary fault no unit may contain, or std::terminate.
 * Integrity uses the restricted path without an event or sink dispatch.
 * The heap is presumed intact and the event has already reached the sinks, so the callback may do anything, such as write files.
 *
 * A hard crash is an access violation, a signal, a pure virtual call or an invalid C runtime parameter.
 * The process state may be corrupt, so the callback runs in restricted mode and should not allocate, lock or call libraries that do.
 * Writing a few bytes with OS calls and returning is safe; anything more is best effort.
 *
 * The callback runs at most once per process.
 * Restricted reports capture only an instruction supplied by the platform. They never unwind the stack.
 * After it returns, the process dies the way it would have without it.
 */

#if !defined(BRASA_ERROR_CRASH)
#error "brasa_error was built without the `error_crash` feature"
#endif

#include <brasa_core/optional.hpp>
#include <brasa_core/span.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/export.h>
#include <brasa_error/fault/fault.hpp>
#include <brasa_error/fault/report.hpp>

#include <cstdint>
#include <source_location>

namespace brasa::err::crash {
    enum class CrashKind : std::uint8_t {
        /// @brief A fault no unit may contain. Integrity is restricted. Other aborts are orderly.
        Abort,
        /// @brief std::terminate, for instance a fault that crossed a noexcept function. Orderly.
        Terminate,
        /// @brief A signal, such as SIGSEGV or a direct call to std::abort. Hard.
        Signal,
        /// @brief An unhandled structured exception on Windows, such as an access violation. Hard.
        Exception,
        /// @brief A call to a pure virtual function. Hard.
        PureCall,
        /// @brief An invalid parameter given to the C runtime. Hard.
        InvalidParameter,
    };

    struct CrashReport {
        CrashKind kind = CrashKind::Abort;
        /// @brief True for a hard crash. See the file description for what the callback may do then.
        bool restricted = false;
        /// @brief The event already delivered to the sinks, for an orderly death. Null in restricted mode.
        const ReportEvent* event = nullptr;
        /// @brief The signal number, for a Signal crash.
        int signal = 0;
        /// @brief The structured exception code, for an Exception crash.
        std::uint32_t exception_code = 0;
        /// @brief Raw return addresses, newest first. For a hard crash they come from a buffer reserved at install.
        Span<const std::uintptr_t> frames;
        /// @brief Short fixed text such as "access violation". Never allocated.
        StringView description;
        /// @brief The kind of a fault that was unwinding on the crashing thread, such as one that crossed a noexcept function.
        Optional<FaultKind> unwinding_fault;
        /// @brief Where that fault was raised.
        std::source_location unwinding_fault_site;
    };

    struct CrashOptions {
        /// @brief Called once when the process dies. Null only writes the crash to stderr.
        void (*on_crash)(const CrashReport& report) = nullptr;
        /// @brief Keeps the system from showing its own crash dialogs, so the process ends right after the callback.
        /// @note Windows only. Covers the Windows Error Reporting window and the debug runtime's abort and assert boxes.
        bool suppress_system_dialogs = false;
    };

    /// @brief Installs the handlers. A later call only replaces the callback; the other options keep their first value.
    ///
    /// @code
    /// err::crash::install({.on_crash = [](const err::crash::CrashReport& report) { save_crash_marker(report); }});
    /// @endcode
    ///
    /// @warning Process-wide. Libraries should leave this call to the application.
    /// @note A platform installation failure rolls back completed hooks and throws std::system_error. Without exceptions, it aborts.
    BRASA_ERROR_API void install(const CrashOptions& options);

    /// @brief Restores the handlers that were active before `install`.
    /// @pre Called on the installing thread, after every ThreadGuard has been destroyed.
    /// @warning A violated precondition or a failed platform restoration terminates the process.
    BRASA_ERROR_API void uninstall() noexcept;

    [[nodiscard]] BRASA_ERROR_API bool installed() noexcept;

    /// @brief Extends the crash handler to the thread that creates it, until it is destroyed.
    ///
    /// `install` covers the thread that calls it, and other threads need this guard for a full report.
    /// On Windows the terminate handler and the stack reserved for a stack overflow are per thread,
    /// and on POSIX so is the stack that signal handlers run on.
    /// Without the guard, a crash on such a thread is still caught, with less detail.
    ///
    /// @code
    /// void worker_main() {
    ///     const err::crash::ThreadGuard crash_guard;
    ///     run_jobs();
    /// }
    /// @endcode
    ///
    /// @note Does nothing when the handler is not installed. Create it on the thread it covers, first thing.
    /// @warning Must be destroyed on the thread that created it, before uninstall. Failure to attach terminates.
    /// @note Windows keeps the reserved stack space until the thread exits. The terminate handler is restored at destruction.
    class BRASA_ERROR_API ThreadGuard {
    public:
        ThreadGuard() noexcept;
        ~ThreadGuard();

        ThreadGuard(const ThreadGuard&) = delete;
        ThreadGuard& operator=(const ThreadGuard&) = delete;

    private:
        void* m_state = nullptr;
    };
}
