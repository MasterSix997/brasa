#pragma once

/**
 * @file format.hpp
 * @brief Formats diagnostic messages and fields through std::format.
 *
 * Kept apart from `result.hpp` so code that only passes Results around does not pay for `<format>`.
 */

#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/error.hpp>
#include <brasa_error/detail/error_view.hpp>

#include <concepts>
#include <format>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace brasa::err {
    namespace detail {
        template<typename T>
        concept StdFormattable = requires { typename std::formatter<T, char>; } && std::semiregular<std::formatter<T, char>>;

        /// @brief A format string checked at compile time, with the location of the call that passed it.
        ///
        /// A default `source_location` cannot follow a parameter pack, so the location travels with the format.
        template<typename... Args>
        struct FormatWithOrigin {
            std::format_string<Args...> text;
            std::source_location origin;

            template<typename S>
                requires std::convertible_to<const S&, std::string_view>
            consteval FormatWithOrigin(const S& format, std::source_location location = std::source_location::current())
                : text(format), origin(location) {}
        };
    }

    template<typename T>
        requires (detail::StdFormattable<T> && !std::convertible_to<const T&, std::string_view> && !std::is_arithmetic_v<T>)
    struct FieldValue<T> {
        static std::string text(const T& value) { return std::format("{}", value); }
    };

    /// @brief Creates an error with a formatted message; the domain is the type of code.
    ///
    /// Arguments are evaluated by the caller, but formatting runs only here, on the failure path.
    /// A message built at runtime goes through `set_message` instead.
    ///
    /// @code
    /// return err::fail(FileError::ReadFailed, "read of '{}' failed at offset {}", path, offset);
    /// @endcode
    template<ErrorDomain Domain, typename... Args>
    [[nodiscard]] Error<Domain> fail(Domain code, detail::FormatWithOrigin<std::type_identity_t<Args>...> format, Args&&... args) {
        Error<Domain> error(code, format.origin);
        error.set_message(std::format(format.text, std::forward<Args>(args)...));
        return error;
    }
}

/// @brief Formats the text produced by `brasa::err::describe`.
template<>
struct std::formatter<brasa::err::ErrorView, char> : std::formatter<std::string_view, char> {
    template<typename Context>
    auto format(const brasa::err::ErrorView& error, Context& context) const {
        const std::string text = brasa::err::describe(error);
        return std::formatter<std::string_view, char>::format(text, context);
    }
};

/// @brief Formats the text produced by `brasa::err::describe`.
template<typename Spec>
struct std::formatter<brasa::err::Error<Spec>, char> : std::formatter<brasa::err::ErrorView, char> {
    template<typename Context>
    auto format(const brasa::err::Error<Spec>& error, Context& context) const {
        return std::formatter<brasa::err::ErrorView, char>::format(error.view(), context);
    }
};
