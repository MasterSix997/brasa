#pragma once

/**
 * @file assert.hpp
 * @brief Raises faults for failed assertions without evaluating unused message arguments.
 *
 * The condition is evaluated once. Message arguments are evaluated only on failure, except Integrity, which never evaluates them.
 * Every assert stays active in release builds, except ERR_ASSERT_DEBUG, which is compiled but not evaluated when NDEBUG is defined.
 * A condition that contains a top-level comma needs its own parentheses.
 *
 * @code
 * ERR_ASSERT_PRECONDITION(world.is_running());
 * ERR_ASSERT_PRECONDITION(index < count, "index {} of {}", index, count);
 * ERR_ASSERT_UNREACHABLE("unknown state {}", state);
 * @endcode
 */

#include <brasa_core/std_format.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/detail/domain.hpp>
#include <brasa_error/export.h>
#include <brasa_error/fault/fault.hpp>
#include <brasa_error/format.hpp>

#include <cstdint>
#include <format>
#include <source_location>
#include <utility>

namespace brasa::err {
    /// @brief Error domain of a failed assert. The fault's kind says which assert, the condition is the `condition` field.
    enum class AssertCode : std::uint8_t { Failed, Unreachable };

    template<>
    struct domain_traits<AssertCode> {
        static constexpr StringView stable_key = "brasa.error.assert_code";
    };

    namespace detail {
        [[noreturn]] BRASA_ERROR_API void integrity_failed(StringView condition, std::source_location site) noexcept;
        [[noreturn]] BRASA_ERROR_API void assert_failed(
            FaultKind kind,
            StringView condition,
            std::source_location site,
            String message
        );

        /// @note Taking the condition through a call keeps MSVC from warning (C4127) when it is a constant.
        [[nodiscard]] constexpr bool assert_fails(bool condition) noexcept {
            return !condition;
        }

        [[nodiscard]] inline String assert_message() {
            return {};
        }

        template<typename... Args>
        [[nodiscard]] String assert_message(std::format_string<Args...> format, Args&&... args) {
            return format_text(format, std::forward<Args>(args)...);
        }
    }
}

// Native MSVC warns (C4127) on a constant condition, so it tests through assert_fails. Other compilers test the condition
// directly: the call would hide from GCC that the condition is false after a [[noreturn]] failure.
#if defined(_MSC_VER) && !defined(__clang__)
    #define IMPL_ERR_ASSERT_FAILS(condition) ::brasa::err::detail::assert_fails(static_cast<bool>(condition))
#else
    #define IMPL_ERR_ASSERT_FAILS(condition) (!static_cast<bool>(condition))
#endif

#define IMPL_ERR_ASSERT(kind, condition, ...) \
    do { \
        if (IMPL_ERR_ASSERT_FAILS(condition)) [[unlikely]] \
            ::brasa::err::detail::assert_failed( \
                ::brasa::err::FaultKind::kind, \
                #condition, \
                ::std::source_location::current(), \
                ::brasa::err::detail::assert_message(__VA_ARGS__) \
            ); \
    } while (false)

/// @brief The caller broke the function's contract. Contained at Unit.
#define ERR_ASSERT_PRECONDITION(condition, ...) IMPL_ERR_ASSERT(Precondition, condition, __VA_ARGS__)

/// @brief The function broke its own contract. Contained at Unit.
#define ERR_ASSERT_POSTCONDITION(condition, ...) IMPL_ERR_ASSERT(Postcondition, condition, __VA_ARGS__)

/// @brief A data structure or subsystem is in a state it must never reach. Contained at Domain.
#define ERR_ASSERT_INVARIANT(condition, ...) IMPL_ERR_ASSERT(Invariant, condition, __VA_ARGS__)

/// @brief Aborts through the restricted path when process-wide state is corrupt.
/// @note Message arguments are checked but never evaluated or formatted.
#define ERR_ASSERT_INTEGRITY(condition, ...)                                                                                               \
    do {                                                                                                                                   \
        if (IMPL_ERR_ASSERT_FAILS(condition)) [[unlikely]] {                                                                           \
            ::brasa::err::detail::integrity_failed(#condition, ::std::source_location::current());                                         \
        }                                                                                                                                  \
        if constexpr (false) {                                                                                                             \
            (void)::brasa::err::detail::assert_message(__VA_ARGS__);                                                                       \
        }                                                                                                                                  \
    } while (false)

/// @brief Marks code that must never run, such as the end of an exhaustive switch. Contained at Domain.
/// @note An expression of a `[[noreturn]]` call, so a function may end with it without returning a value.
#define ERR_ASSERT_UNREACHABLE(...)                                                                                                        \
    ::brasa::err::detail::assert_failed(                                                                                                   \
        ::brasa::err::FaultKind::Unreachable,                                                                                              \
        {},                                                                                                                                \
        ::std::source_location::current(),                                                                                                 \
        ::brasa::err::detail::assert_message(__VA_ARGS__)                                                                                  \
    )

#if defined(NDEBUG)
/// @brief A check too costly for release. Contained at Unit. Compiled but not evaluated when NDEBUG is defined.
#define ERR_ASSERT_DEBUG(condition, ...) \
    do { \
        if constexpr (false) \
            IMPL_ERR_ASSERT(DebugCheck, condition, __VA_ARGS__); \
    } while (false)
#else
/// @brief A check too costly for release. Contained at Unit. Compiled but not evaluated when NDEBUG is defined.
#define ERR_ASSERT_DEBUG(condition, ...) IMPL_ERR_ASSERT(DebugCheck, condition, __VA_ARGS__)
#endif
