#pragma once

/**
 * @file format.hpp
 * @brief Creates errors with formatted messages, and makes errors and their fields work with `std::format`.
 *
 * It is separate so that code that only returns or propagates errors does not include `<format>`.
 */

#include <brasa_core/std_format.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/error.hpp>
#include <brasa_error/detail/error_view.hpp>

#include <concepts>
#include <format>
#include <source_location>
#include <string_view>
#include <type_traits>
#include <utility>

namespace brasa::err {
    namespace detail {
        template<typename T>
        concept StdFormattable = requires { typename std::formatter<T, char>; } && std::semiregular<std::formatter<T, char>>;

        /// @brief Holds a format string checked at compile time and the location of the call that passed it.
        ///
        /// The location is captured here because a `source_location` parameter with a default value cannot follow a parameter pack.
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
        requires (detail::StdFormattable<T> && !std::convertible_to<const T&, StringView> && !std::is_arithmetic_v<T>)
    struct FieldValue<T> {
        static String text(const T& value) { return format_text("{}", value); }
    };

    /// @brief Creates an error with a formatted message.
    ///
    /// If the message is known only at run time, create the error without it and call `set_message()`.
    ///
    /// @code
    /// return err::fail(FileError::ReadFailed, "read of '{}' failed at offset {}", path, offset);
    /// @endcode
    ///
    /// @param code The error code. Its type determines the domain.
    /// @param format Format string, checked at compile time against the types of `args`. The location of the call becomes the origin.
    /// @param args The values to format. The error does not refer to them.
    template<ErrorDomain Domain, typename... Args>
    [[nodiscard]] Error<Domain> fail(Domain code, detail::FormatWithOrigin<std::type_identity_t<Args>...> format, Args&&... args) {
        Error<Domain> error(code, format.origin);
        error.set_message(format_text(format.text, std::forward<Args>(args)...));
        return error;
    }
}

/// @brief Formats an error as the text returned by `brasa::err::describe()`.
template<>
struct std::formatter<brasa::err::ErrorView, char> : std::formatter<brasa::StringView, char> {
    template<typename Context>
    auto format(const brasa::err::ErrorView& error, Context& context) const {
        const brasa::String text = brasa::err::describe(error);
        return std::formatter<brasa::StringView, char>::format(text, context);
    }
};

/// @brief Formats an error as the text returned by `brasa::err::describe()`.
template<typename Spec>
struct std::formatter<brasa::err::Error<Spec>, char> : std::formatter<brasa::err::ErrorView, char> {
    template<typename Context>
    auto format(const brasa::err::Error<Spec>& error, Context& context) const {
        return std::formatter<brasa::err::ErrorView, char>::format(error.view(), context);
    }
};
