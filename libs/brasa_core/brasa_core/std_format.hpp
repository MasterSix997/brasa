#pragma once

/**
 * @file std_format.hpp
 * @brief Makes the text types of the library work with `std::format`, and adds `format_text()`, which returns a `String`.
 *
 * `StringView`, `String` and `FixedString` accept the same format specifications as `std::string_view`, such as `{:>10}`.
 *
 * It is separate so that the headers of the text types do not include `<format>`.
 */

#include <brasa_core/export.h>
#include <brasa_core/fixed_string.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>

#include <cstdint>
#include <format>
#include <string_view>

namespace brasa {
    namespace detail {
        [[nodiscard]] BRASA_CORE_API String format_text(std::string_view format, std::format_args args);
    }

    /// @brief Formats the arguments like `std::format`, but returns a `String`.
    ///
    /// The `String` uses the default allocator.
    /// If an allocation of the `String` fails, reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
    ///
    /// @param format Format string, checked at compile time against the types of `args`.
    /// @param args The values to format. The result does not refer to them.
    template<typename... Args>
    [[nodiscard]] String format_text(std::format_string<Args...> format, Args&&... args) {
        return detail::format_text(format.get(), std::make_format_args(args...));
    }
}

template<>
struct std::formatter<brasa::StringView, char> : std::formatter<std::string_view, char> {
    template<typename Context>
    auto format(brasa::StringView text, Context& context) const {
        return std::formatter<std::string_view, char>::format(std::string_view(text.data(), text.size()), context);
    }
};

template<>
struct std::formatter<brasa::String, char> : std::formatter<brasa::StringView, char> {};

template<std::uint32_t Bytes>
struct std::formatter<brasa::FixedString<Bytes>, char> : std::formatter<brasa::StringView, char> {};
