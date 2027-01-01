#pragma once

#include <brasa_core/export.h>
#include <brasa_core/string_view.hpp>

#include <compare>
#include <type_traits>

namespace brasa {
    namespace detail {
        /// True for the types that hold their own text, such as `String` and `FixedString`.
        ///
        /// These types use the comparisons below, and `DefaultHash` gives them the same hash as a `StringView` of the same text.
        template<typename T>
        inline constexpr bool IS_OWNED_TEXT = false;

        // Each comparison is a single template for every pair of types.
        // If each class declared its own, comparing a `String` with a `FixedString` would be ambiguous.
        template<typename Left, typename Right>
        concept ComparableText = (IS_OWNED_TEXT<Left> || IS_OWNED_TEXT<Right>)
            && std::is_convertible_v<const Left&, StringView>
            && std::is_convertible_v<const Right&, StringView>;

        /// Reports a text that does not fit in a `FixedString` through `fail()`.
        [[noreturn]] BRASA_CORE_API void fail_full_string() noexcept;
    }

    template<typename Left, typename Right>
        requires detail::ComparableText<Left, Right>
    [[nodiscard]] constexpr bool operator==(const Left& left, const Right& right) noexcept {
        return StringView(left) == StringView(right);
    }

    /// @brief Compares the texts byte by byte, as unsigned values.
    ///
    /// For valid UTF-8, this is the order of the code points, not the alphabetical order of a language.
    template<typename Left, typename Right>
        requires detail::ComparableText<Left, Right>
    [[nodiscard]] constexpr std::strong_ordering operator<=>(const Left& left, const Right& right) noexcept {
        return StringView(left) <=> StringView(right);
    }
}
