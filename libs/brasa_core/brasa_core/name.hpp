#pragma once

#include <brasa_core/c/name.h>
#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/hash/fnv.hpp>
#include <brasa_core/string_view.hpp>

#include <compare>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace brasa {
    /// @brief Identifies a name by the 64-bit hash of its text.
    ///
    /// Comparing and copying a `Name` costs the same as comparing and copying a 64-bit integer.
    /// The hash depends only on the bytes of the text, so it is the same on every platform and can be saved to a file.
    /// Texts that differ only in uppercase and lowercase letters are different names.
    ///
    /// `Name` does not store the text, and two texts with the same hash produce equal names.
    /// To get the text back or to detect that case, add the texts to a `NameTable`.
    ///
    /// A default-constructed `Name` means no name, and so does one whose bytes are all zero.
    class Name {
    public:
        constexpr Name() noexcept = default;

        /// @brief Creates the name of `text`, or an empty name if `text` is empty.
        constexpr explicit Name(StringView text) noexcept
            : m_hash(hash_of(text)) {}

        /// @brief Returns the name with a known hash, such as one read from a file or a `brasa_name_t`.
        ///
        /// @param hash The hash of the name. Zero means no name.
        [[nodiscard]] static constexpr Name from_hash(std::uint64_t hash) noexcept {
            Name name;
            name.m_hash = hash;
            return name;
        }

        /// @brief Returns the hash of the name, or zero if there is no name.
        ///
        /// In C, it is the value of a `brasa_name_t`.
        [[nodiscard]] constexpr std::uint64_t hash() const noexcept { return m_hash; }

        /// @brief Returns `true` if there is no name.
        [[nodiscard]] constexpr bool empty() const noexcept { return m_hash == 0; }

        [[nodiscard]] friend constexpr bool operator==(Name left, Name right) noexcept = default;

        /// @brief Compares the hashes.
        ///
        /// The resulting order is always the same, but it is not alphabetical.
        [[nodiscard]] friend constexpr std::strong_ordering operator<=>(Name left, Name right) noexcept = default;

    private:
        static constexpr std::uint64_t hash_of(StringView text) noexcept {
            if (text.empty())
                return 0;

            // Zero means no name, so a text whose hash is zero uses 1.
            const std::uint64_t hash = fnv1a64(text);
            return hash != 0 ? hash : 1;
        }

        std::uint64_t m_hash = 0;
    };

    template<>
    struct is_zero_constructible<Name> : std::true_type {};

    namespace literals {
        /// @brief Hashes a string literal at compile time, as in `"Position"_name`.
        [[nodiscard]] consteval Name operator""_name(const char* text, std::size_t size) noexcept {
            return Name(StringView(text, static_cast<std::uint32_t>(size)));
        }
    }
}
