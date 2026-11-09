#pragma once

#include <brasa_core/nameof.hpp>
#include <brasa_core/hash/fnv.hpp>

#include <cstdint>
#include <functional>
#include <string_view>
#include <type_traits>

namespace brasa::core::type {
    /// @brief Stable identity for a type: the FNV-1a 64-bit hash of its qualified name.
    /// Deterministic across program runs, translation units and dynamic libraries — unlike `typeid`/`std::type_index`.
    /// A default-constructed id is the null id (no type).
    struct TypeId {
        uint64_t value = 0;

        /// @brief Identity of an arbitrary type name.
        /// Hashing a name equal to a C++ type's qualified name yields that type's id, by design.
        [[nodiscard]] static constexpr TypeId from_name(const std::string_view qualified_name) {
            return TypeId{hash::fnv1a_64(qualified_name)};
        }

        [[nodiscard]] constexpr bool is_null() const {
            return value == 0;
        }

        constexpr bool operator==(const TypeId&) const = default;
        constexpr auto operator<=>(const TypeId&) const = default;
    };

    struct TypeIdHash {
        [[nodiscard]] size_t operator()(const TypeId id) const noexcept {
            return std::hash<uint64_t>{}(id.value);
        }
    };

    /// Qualified name of `T` (e.g. "game::Position").
    /// cv/ref qualifiers are stripped first, so `T`, `const T&` and `T&&` all name the same type.
    template<typename T>
    [[nodiscard]] consteval std::string_view qualified_name_of() {
        return nameof::nameof_full_type<std::remove_cvref_t<T>>();
    }

    /// Unqualified name of `T` (e.g. "Position"), for human-facing search, may collide.
    template<typename T>
    [[nodiscard]] consteval std::string_view short_name_of() {
        return nameof::nameof_short_type<std::remove_cvref_t<T>>();
    }

    /// Identity of the C++ type `T`: `TypeId::from_name(qualified_name_of<T>())`, resolved at compile time.
    template<typename T>
    [[nodiscard]] consteval TypeId type_id_of() {
        return TypeId::from_name(qualified_name_of<T>());
    }
}
