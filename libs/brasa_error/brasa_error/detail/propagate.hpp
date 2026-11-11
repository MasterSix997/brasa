#pragma once

/**
 * @file propagate.hpp
 * @brief Propagates and translates failures through early-return macros.
 *
 * Propagation preserves an error when the enclosing function allows its domains.
 * Translation creates a new error and keeps the original failure as its cause.
 */

#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/error.hpp>
#include <brasa_error/detail/group.hpp>
#include <brasa_error/result.hpp>

#include <source_location>
#include <utility>

namespace brasa::err::detail {
    /// @brief Holds a failure until the return statement converts it to the enclosing function's Result type.
    ///
    /// This is how the `ERR_` macros return without spelling the function's success type or error specification.
    template<typename Source>
    struct Propagation {
        Error<Source> failure;

        /// @note Never allocates.
        template<typename T, typename Target>
            requires WidensTo<Source, Target>
        operator Result<T, Target>() && {
            return Result<T, Target>(std::move(failure));
        }
    };

    template<typename Source>
    [[nodiscard]] Propagation<Source> propagate(Error<Source>&& error) noexcept {
        return {std::move(error)};
    }

    /// @brief A new failure for an API boundary, with the original error kept as its cause.
    /// @note The cause keeps its own origin and context. Attaching it allocates.
    template<typename Source, ErrorDomain Domain>
    [[nodiscard]] Propagation<Domain> translate(
        Error<Source>&& cause, Domain code, std::source_location origin) {
        Error<Domain> mapped(code, origin);
        mapped.set_cause(std::move(cause));
        return {std::move(mapped)};
    }
}

namespace brasa::err {
    /// @brief Success marker whose error specification is inferred from the destination Status.
    struct Ok {
        template<typename Spec>
        operator Status<Spec>() const noexcept {
            return {};
        }
    };

    /// @brief Success for a function returning Status, without repeating its error specification.
    ///
    /// @code
    /// return brasa::err::ok();
    /// @endcode
    [[nodiscard]] constexpr Ok ok() noexcept {
        return {};
    }
}

#define IMPL_ERR_CONCAT_INNER(a, b) a##b
#define IMPL_ERR_CONCAT(a, b) IMPL_ERR_CONCAT_INNER(a, b)

#define IMPL_ERR_TRY(var, decl, ...) \
    auto var = (__VA_ARGS__); \
    if (!var.has_value()) \
        return ::brasa::err::detail::propagate(std::move(var).assume_error()); \
    decl = std::move(var).assume_value()

#define IMPL_ERR_TRY_MAP(var, decl, code, ...) \
    auto var = (__VA_ARGS__); \
    if (!var.has_value()) \
        return ::brasa::err::detail::translate( \
            std::move(var).assume_error(), (code), std::source_location::current()); \
    decl = std::move(var).assume_value()

#define IMPL_ERR_CHECK(var, ...) \
    do { \
        auto var = (__VA_ARGS__); \
        if (!var.has_value()) \
            return ::brasa::err::detail::propagate(std::move(var).assume_error()); \
    } while (false)

#define IMPL_ERR_CHECK_MAP(var, code, ...) \
    do { \
        auto var = (__VA_ARGS__); \
        if (!var.has_value()) \
            return ::brasa::err::detail::translate( \
                std::move(var).assume_error(), (code), std::source_location::current()); \
    } while (false)

/// @brief Declares decl from the success value, or returns the failure unchanged from the enclosing function.
///
/// The expression is evaluated once, and the success value is moved into decl.
/// The enclosing function must return a Result or Status whose specification allows every domain of the expression.
///
/// @code
/// ERR_TRY(auto contents, read_file(path));
/// @endcode
///
/// @warning Expands to several statements, so it needs braces as the body of an if or a loop.
/// A do/while wrapper would hide decl from the statements after it.
/// @note Use a type alias when decl's type contains a comma, such as `std::pair<int, int>`.
#define ERR_TRY(decl, ...) \
    IMPL_ERR_TRY(IMPL_ERR_CONCAT(brasa_err_try_, __COUNTER__), decl, __VA_ARGS__)

/// @brief Same as `ERR_TRY`, but a failure returns a new error from code, with the original as its cause.
///
/// code is evaluated only on failure, and the new error's origin is the macro call. Translation allocates.
///
/// @code
/// ERR_TRY_MAP(auto contents, LoadError::ReadFailed, read_file(path));
/// @endcode
#define ERR_TRY_MAP(decl, code, ...) \
    IMPL_ERR_TRY_MAP(IMPL_ERR_CONCAT(brasa_err_try_, __COUNTER__), decl, code, __VA_ARGS__)

/// @brief Returns the failure unchanged from the enclosing function; a success value is discarded.
///
/// Accepts Result and Status, and is a single statement, so it works as the body of an if without braces.
///
/// @code
/// ERR_CHECK(write_file(path, contents));
/// @endcode
#define ERR_CHECK(...) \
    IMPL_ERR_CHECK(IMPL_ERR_CONCAT(brasa_err_check_, __COUNTER__), __VA_ARGS__)

/// @brief Same as `ERR_CHECK`, but a failure returns a new error from code, with the original as its cause.
///
/// @code
/// ERR_CHECK_MAP(SaveError::WriteFailed, write_file(path, contents));
/// @endcode
#define ERR_CHECK_MAP(code, ...) \
    IMPL_ERR_CHECK_MAP(IMPL_ERR_CONCAT(brasa_err_check_, __COUNTER__), code, __VA_ARGS__)
