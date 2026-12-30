#pragma once

#include <brasa_core/string_view.hpp>

#include <cstdint>

// The names of types and enumerators come from the signature of a function template, where the compiler writes the template arguments.
#if defined(_MSC_VER) && !defined(__clang__)
#define BRASA_DETAIL_SIGNATURE __FUNCSIG__
#else
#define BRASA_DETAIL_SIGNATURE __PRETTY_FUNCTION__
#endif

namespace brasa::detail {
    constexpr bool is_digit(char character) noexcept {
        return character >= '0' && character <= '9';
    }

    // Bytes above 0x7F belong to identifiers with characters outside ASCII.
    constexpr bool is_identifier(char character) noexcept {
        const char lower = ascii_lower(character);
        return (lower >= 'a' && lower <= 'z') || is_digit(character) || character == '_' || static_cast<std::uint8_t>(character) > 0x7F;
    }
}
