#pragma once

#include <brasa_core/export.h>

#include <cstddef>
#include <cstdint>

namespace brasa {
    enum class FailureKind : std::uint8_t {
        OutOfMemory,
        Precondition
    };

    /// @brief Describes a fatal failure.
    ///
    /// `message` and `file` are null-terminated strings that `FailureInfo` does not own. Both can be null.
    /// `message` is expected to be a static string.
    ///
    /// `size` and `alignment` are used only by `FailureKind::OutOfMemory` and describe the failed allocation, in bytes.
    /// `size` is `SIZE_MAX` if the size of an array overflowed.
    struct FailureInfo {
        FailureKind kind = FailureKind::Precondition;
        const char* message = nullptr;
        const char* file = nullptr;
        std::uint32_t line = 0;
        std::size_t size = 0;
        std::size_t alignment = 0;
    };

    /// @brief Handles a fatal failure, on the thread where it happened.
    ///
    /// The handler can end the process itself. If it returns, `fail()` aborts.
    ///
    /// @param info Describes the failure. Valid only during the call.
    /// @param context The `context` of the `FailureHook` that holds the handler.
    /// @note Thread safety: the handler can be called from several threads at the same time.
    /// @warning The handler must not throw. If it does, `std::terminate()` is called.
    using FailureHandler = void (*)(const FailureInfo& info, void* context);

    /// @brief Holds a failure handler and the `context` passed to it.
    ///
    /// With a null `handler`, failures are written to `stderr` and `context` is ignored.
    struct FailureHook {
        FailureHandler handler = nullptr;
        void* context = nullptr;
    };

    /// @brief Sets the handler that `fail()` calls.
    ///
    /// Each copy of `brasa_core` linked into the program has its own handler.
    /// If a DLL links the library statically, a handler set in the executable does not receive the failures of the DLL.
    ///
    /// @return The previous hook. Its `handler` is null if none was set.
    /// @pre The handler and its context stay valid while the hook is installed.
    /// They must also outlive any call to `fail()` that started before the hook was replaced, because it can still use them.
    /// @note Thread safety: can be called from several threads at the same time, including during a call to `fail()`.
    BRASA_CORE_API FailureHook set_failure_hook(FailureHook hook) noexcept;

    /// @brief Reports a fatal failure and ends the program.
    ///
    /// Calls the handler set with `set_failure_hook()`, or writes the failure to `stderr` if there is none. Aborts if the handler returns.
    /// If the handler itself causes another failure, that one is written to `stderr` instead of calling the handler again.
    ///
    /// @note Thread safety: can be called from several threads at the same time.
    [[noreturn]] BRASA_CORE_API void fail(const FailureInfo& info) noexcept;

    namespace detail {
        [[noreturn]] BRASA_CORE_API void fail_precondition(const char* message, const char* file, std::uint32_t line) noexcept;
    }
}

#if defined(NDEBUG)
/// @brief Reports `FailureKind::Precondition` through `fail()` if `condition` is false.
///
/// The report also includes the file and line of the check. In a constant expression, a false condition is a compilation error.
///
/// The check is disabled when `NDEBUG` is defined. In that case, `condition` must still compile but is not evaluated.
/// Wrap an argument in parentheses if it contains a comma outside parentheses, as in `(std::is_same_v<A, B>)`.
///
/// @param condition Expression to check. It must not have side effects that the program needs.
/// @param message Static string that describes the failure, or `nullptr`.
#define BRASA_PRECONDITION(condition, message) static_cast<void>(false && static_cast<bool>(condition))
#else
/// @brief Reports `FailureKind::Precondition` through `fail()` if `condition` is false.
///
/// The report also includes the file and line of the check. In a constant expression, a false condition is a compilation error.
///
/// The check is disabled when `NDEBUG` is defined. In that case, `condition` must still compile but is not evaluated.
/// Wrap an argument in parentheses if it contains a comma outside parentheses, as in `(std::is_same_v<A, B>)`.
///
/// @param condition Expression to check. It must not have side effects that the program needs.
/// @param message Static string that describes the failure, or `nullptr`.
#define BRASA_PRECONDITION(condition, message)                                                                                             \
    ((condition) ? static_cast<void>(0) : ::brasa::detail::fail_precondition((message), __FILE__, static_cast<::std::uint32_t>(__LINE__)))
#endif
