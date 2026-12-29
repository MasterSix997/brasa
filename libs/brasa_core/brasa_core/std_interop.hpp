#pragma once

/**
 * @file std_interop.hpp
 * @brief Lets the standard library use temporary `Span` and `StringView` objects, and converts a `StringView` to `std::string_view`.
 *
 * This header tells the standard library that `Span` and `StringView` are views that do not own their elements. As a result:
 * - A temporary `Span` of mutable elements converts to a `std::span` of mutable elements. Without this header, only a named `Span` does.
 * - `std::ranges` algorithms that receive a temporary view return a usable iterator instead of `std::ranges::dangling`.
 *
 * It is separate so that `span.hpp` and `string_view.hpp` do not include `<ranges>` and `<string_view>`.
 *
 * @warning Include it before any code that uses `Span` or `StringView` with `std::ranges` or converts them to `std::span`.
 * Including it later is an error that the compiler may not report.
 */

#include <brasa_core/span.hpp>
#include <brasa_core/string_view.hpp>

#include <ranges>
#include <string_view>

namespace brasa {
    /// @brief Converts a `StringView` to a `std::string_view` of the same text, without copying it.
    ///
    /// @return A view that is valid for as long as the text is.
    [[nodiscard]] constexpr std::string_view to_std_string_view(StringView text) noexcept {
        return std::string_view(text.data(), text.size());
    }
}

template<typename T>
inline constexpr bool std::ranges::enable_borrowed_range<brasa::Span<T>> = true;

template<typename T>
inline constexpr bool std::ranges::enable_view<brasa::Span<T>> = true;

template<>
inline constexpr bool std::ranges::enable_borrowed_range<brasa::StringView> = true;

template<>
inline constexpr bool std::ranges::enable_view<brasa::StringView> = true;
