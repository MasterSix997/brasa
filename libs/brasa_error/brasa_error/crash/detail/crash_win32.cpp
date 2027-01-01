#include "platform.hpp"
#include <brasa_core/string_view.hpp>
#include <brasa_error/fault/detail/transport.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#if defined(_MSC_VER)
#include <crtdbg.h>
#endif

#include <csignal>
#include <cstdlib>
#include <exception>
#include <new>

namespace brasa::err::crash::detail {
    namespace {
        LPTOP_LEVEL_EXCEPTION_FILTER g_previous_filter = nullptr;
        _purecall_handler g_previous_purecall = nullptr;
        _invalid_parameter_handler g_previous_invalid_parameter = nullptr;
        void (*g_previous_abort)(int) = SIG_DFL;

        bool g_dialogs_suppressed = false;
        UINT g_previous_error_mode = 0;
        unsigned int g_previous_abort_behavior = 0;
#if defined(_MSC_VER)
        int g_previous_assert_report_mode = 0;
        _HFILE g_previous_assert_report_file = nullptr;
#endif

        // C++ exceptions travel as structured exceptions: Microsoft's runtime marks them with 0xE06D7363,
        // GCC's with codes that end in "GCC". The runtime's own filter turns an uncaught one into std::terminate.
        bool is_cxx_exception(DWORD code) noexcept {
            return code == 0xE06D7363 || code == 0x20474343 || code == 0x21474343 || code == 0x22474343;
        }

        StringView exception_description(DWORD code) noexcept {
            switch (code) {
                case EXCEPTION_ACCESS_VIOLATION:
                    return "access violation";
                case EXCEPTION_STACK_OVERFLOW:
                    return "stack overflow";
                case EXCEPTION_INT_DIVIDE_BY_ZERO:
                    return "integer division by zero";
                case EXCEPTION_ILLEGAL_INSTRUCTION:
                    return "illegal instruction";
                case EXCEPTION_IN_PAGE_ERROR:
                    return "in-page error";
                default:
                    return "unhandled structured exception";
            }
        }

        LONG WINAPI on_exception(EXCEPTION_POINTERS* info) {
            const DWORD code = info->ExceptionRecord->ExceptionCode;
            // The runtime's filter sends a C++ exception to std::terminate, whose handler is per thread on Windows.
            // Setting it here, on the thread that failed, gets the exception and its message to the orderly path.
            if (is_cxx_exception(code))
                set_terminate_handler_on_this_thread();
            else
                hard_crash(
                    CrashKind::Exception,
                    exception_description(code),
                    0,
                    static_cast<std::uint32_t>(code),
                    reinterpret_cast<std::uintptr_t>(info->ExceptionRecord->ExceptionAddress)
                );

            // Chaining keeps the filter installed before this one working, such as the runtime's,
            // which sends C++ exceptions to the terminate handler. Without one, the system handles the crash as usual.
            return g_previous_filter ? g_previous_filter(info) : EXCEPTION_CONTINUE_SEARCH;
        }

        void suppress_dialogs() noexcept {
            g_dialogs_suppressed = true;
            g_previous_error_mode = GetErrorMode();
            SetErrorMode(g_previous_error_mode | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
            g_previous_abort_behavior = _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#if defined(_MSC_VER)
            g_previous_assert_report_mode = _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
            g_previous_assert_report_file = _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
#endif
        }

        void restore_dialogs() noexcept {
            if (!g_dialogs_suppressed)
                return;

            g_dialogs_suppressed = false;
            SetErrorMode(g_previous_error_mode);
            _set_abort_behavior(g_previous_abort_behavior, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#if defined(_MSC_VER)
            _CrtSetReportMode(_CRT_ASSERT, g_previous_assert_report_mode);
            _CrtSetReportFile(_CRT_ASSERT, g_previous_assert_report_file);
#endif
        }

        void __cdecl on_purecall() {
            hard_crash(CrashKind::PureCall, "pure virtual function call", 0, 0);
            std::abort();
        }

        void __cdecl on_invalid_parameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, std::uintptr_t) {
            hard_crash(CrashKind::InvalidParameter, "invalid parameter given to the C runtime", 0, 0);
            std::abort();
        }

        void __cdecl on_abort_signal(int signal) {
            hard_crash(CrashKind::Signal, "abort", signal, 0);
        }
    }

    std::error_code platform_install(const CrashOptions& options) noexcept {
        ULONG guarantee = 32 * 1024;
        if (!SetThreadStackGuarantee(&guarantee))
            return {static_cast<int>(GetLastError()), std::system_category()};

        const auto previous_abort = std::signal(SIGABRT, on_abort_signal);
        if (previous_abort == SIG_ERR)
            return std::make_error_code(std::errc::invalid_argument);

        g_previous_abort = previous_abort;
        if (options.suppress_system_dialogs)
            suppress_dialogs();

        g_previous_filter = SetUnhandledExceptionFilter(on_exception);
        g_previous_purecall = _set_purecall_handler(on_purecall);
        g_previous_invalid_parameter = _set_invalid_parameter_handler(on_invalid_parameter);
        return {};
    }

    std::error_code platform_uninstall() noexcept {
        if (std::signal(SIGABRT, g_previous_abort) == SIG_ERR)
            return std::make_error_code(std::errc::invalid_argument);

        SetUnhandledExceptionFilter(g_previous_filter);
        _set_purecall_handler(g_previous_purecall);
        _set_invalid_parameter_handler(g_previous_invalid_parameter);
        restore_dialogs();
        return {};
    }

    namespace {
        struct ThreadState {
            DWORD owner;
            std::terminate_handler previous;
        };
    }

    void* platform_attach_thread() noexcept {
        auto* state = new (std::nothrow) ThreadState{GetCurrentThreadId(), std::get_terminate()};
        if (!state)
            return nullptr;

        ULONG guarantee = 32 * 1024;
        if (!SetThreadStackGuarantee(&guarantee)) {
            delete state;
            return nullptr;
        }
        set_terminate_handler_on_this_thread();
        return state;
    }

    std::error_code platform_detach_thread(void* state) noexcept {
        // SAFETY: state is the live ThreadState returned by platform_attach_thread.
        auto* thread = static_cast<ThreadState*>(state);
        if (thread->owner != GetCurrentThreadId())
            return std::make_error_code(std::errc::operation_not_permitted);

        std::set_terminate(thread->previous);
        delete thread;
        return {};
    }

    void write_raw(StringView text) noexcept {
        err::detail::write_restricted(text);
    }
}
