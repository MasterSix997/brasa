#pragma once

#include <brasa_core/hash/fnv.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/text/detail/text.hpp>

#include <bit>
#include <concepts>
#include <cstdint>
#include <type_traits>

namespace brasa {
    /// @brief Hashes the keys of `HashMap` and `HashSet`, unless the container uses another hash type.
    ///
    /// Supports integers, enumerations, pointers, texts and types with a `hash()` function that returns `std::uint64_t`.
    /// To use another type as a key, add that function to it, specialize `DefaultHash` or pass a hash type to the container.
    ///
    /// Pointers are hashed by address, including `const char*`. To use the text as the key, choose `StringView` or `String`.
    ///
    /// A hash type must be default-constructible and have an `operator()` that receives a key and returns `std::uint64_t`.
    /// Equal keys must have equal hashes, and `operator()` must not throw.
    /// The containers mix the bits of the result, so `operator()` can simply return the value of an integer.
    ///
    /// A hash type can also declare a type called `Lookup`, to which the keys convert.
    /// The containers then receive, hash and compare keys as a `Lookup` instead of a `const Key&`.
    /// `DefaultHash` declares it as `StringView` for texts, so searching for a `String` key does not require creating a `String`.
    ///
    /// @warning These hashes are only for hash tables. To save a hash to a file, use `Name` or `fnv1a64()`.
    template<typename Key>
    struct DefaultHash {
        [[nodiscard]] constexpr std::uint64_t operator()(const Key& key) const noexcept {
            if constexpr (std::is_integral_v<Key> || std::is_enum_v<Key>) {
                return static_cast<std::uint64_t>(key);
            } else if constexpr (std::is_pointer_v<Key>) {
                return reinterpret_cast<std::uintptr_t>(key);
            } else {
                static_assert(
                    requires {
                        { key.hash() } -> std::same_as<std::uint64_t>;
                    },
                    "this key type has no default hash"
                );
                return key.hash();
            }
        }
    };

    /// @brief Hashes texts.
    ///
    /// A `StringView`, a `String` and a `FixedString` with the same text have the same hash.
    template<typename Key>
        requires(std::is_same_v<Key, StringView> || detail::IS_OWNED_TEXT<Key>)
    struct DefaultHash<Key> {
        using Lookup = StringView;

        [[nodiscard]] constexpr std::uint64_t operator()(StringView text) const noexcept { return fnv1a64(text); }
    };

    /// @brief Combines a hash with one more value, to hash a type that has several members.
    ///
    /// The order of the values changes the result.
    ///
    /// @param seed The hash of the values already combined. In the first call, the first value or its hash.
    /// @param value The value to add, or its hash.
    [[nodiscard]] constexpr std::uint64_t hash_combine(std::uint64_t seed, std::uint64_t value) noexcept {
        const std::uint64_t mixed = (std::rotl(seed, 26) ^ value) * 0x9e3779b97f4a7c15u;
        return mixed ^ (mixed >> 32);
    }
}
