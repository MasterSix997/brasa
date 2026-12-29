#pragma once

#include <brasa_core/export.h>

#include <cstddef>
#include <cstdint>

namespace brasa {
    enum class FailureKind : std::uint8_t {
        OutOfMemory,
        Precondition
    };

    /// @brief Describes a fatal failure for the failure handler.
    ///
    /// `message` and `file` borrow null-terminated text. Use static text for `message`, or `nullptr` when there is no message.
    /// A null `file` omits the source location from the default diagnostic.
    ///
    /// For `FailureKind::OutOfMemory`, `size` and `alignment` describe the failed request in bytes.
    struct FailureInfo {
        FailureKind kind = FailureKind::Precondition;
        const char* message = nullptr;
        const char* file = nullptr;
        std::uint32_t line = 0;
        std::size_t size = 0;
        std::size_t alignment = 0;
    };

    /// @brief Receives a fatal failure on the reporting thread.
    ///
    /// `info` is borrowed only during the call. The handler may terminate the process itself. Returning lets `fail()` abort it.
    ///
    /// @note Thread safety: concurrent failures can invoke the same handler. Synchronize any shared state it accesses.
    ///
    /// @warning Letting an exception escape the handler calls `std::terminate()`.
    using FailureHandler = void (*)(const FailureInfo& info, void* context);

    /// @brief Selects how fatal failures are reported.
    ///
    /// A null `handler` selects the default diagnostic on `stderr` and ignores `context`.
    /// Otherwise, the library passes `context` unchanged to the handler without taking ownership.
    struct FailureHook {
        FailureHandler handler = nullptr;
        void* context = nullptr;
    };

    /// @brief Replaces the failure hook for this linked instance of `brasa_core`.
    ///
    /// Replacement does not wait for failures that already obtained the previous hook. Those calls can still invoke its handler.
    ///
    /// @pre Keep the installed handler and its context valid until the hook is replaced and no call can still use it.
    /// @return The previous handler and context, which can be restored while they are still valid.
    /// @note Thread safety: can run concurrently with `fail()` and other hook replacements.
    BRASA_CORE_API FailureHook set_failure_hook(FailureHook hook) noexcept;

    /// @brief Reports a fatal failure and aborts if reporting returns.
    ///
    /// Calls the installed handler with `info`. With no custom handler, or if a handler reports another failure on the same thread,
    /// writes the diagnostic to `stderr` instead.
    ///
    /// @pre `info` and its borrowed text remain valid throughout reporting.
    [[noreturn]] BRASA_CORE_API void fail(const FailureInfo& info) noexcept;

    namespace detail {
        [[noreturn]] BRASA_CORE_API void fail_precondition(const char* message, const char* file, std::uint32_t line) noexcept;
    }
}

#if defined(NDEBUG)
/// @brief Checks a caller precondition when `NDEBUG` is not defined.
///
/// An enabled check evaluates `condition` once. If false, it reports `FailureKind::Precondition` with the call site and `message`.
/// Supply static, null-terminated text or `nullptr` for `message`. It is evaluated only on failure.
/// A failed enabled check is an error in constant evaluation.
///
/// With `NDEBUG`, `condition` still has to compile but is not evaluated, and `message` is ignored.
/// Keep side effects the caller relies on outside the check. Enclose an argument containing a top-level comma in parentheses.
#define BRASA_PRECONDITION(condition, message) static_cast<void>(false && static_cast<bool>(condition))
#else
/// @brief Checks a caller precondition when `NDEBUG` is not defined.
///
/// An enabled check evaluates `condition` once. If false, it reports `FailureKind::Precondition` with the call site and `message`.
/// Supply static, null-terminated text or `nullptr` for `message`. It is evaluated only on failure.
/// A failed enabled check is an error in constant evaluation.
///
/// With `NDEBUG`, `condition` still has to compile but is not evaluated, and `message` is ignored.
/// Keep side effects the caller relies on outside the check. Enclose an argument containing a top-level comma in parentheses.
#define BRASA_PRECONDITION(condition, message)                                                                                             \
    ((condition) ? static_cast<void>(0) : ::brasa::detail::fail_precondition((message), __FILE__, static_cast<::std::uint32_t>(__LINE__)))
#endif
