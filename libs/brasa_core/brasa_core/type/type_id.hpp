#pragma once

#include <brasa_core/hash/fnv.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/type/type_name.hpp>

#include <compare>
#include <cstddef>
#include <cstdint>

namespace brasa {
    /// @brief Identifies a type by the hash of its name.
    ///
    /// Use `type_id_of()` to get the `TypeId` of a type. A default-constructed `TypeId` is null and identifies no type.
    ///
    /// The name comes from `type_name()`, so the value is the same in every translation unit and module built with the same compiler.
    ///
    /// @warning The value can differ between compilers. Do not save it to a file or send it to another program.
    /// @warning Different types with the same name have the same `TypeId`.
    /// This can happen with types in the anonymous namespaces of different files, or with local types of different functions.
    struct TypeId {
        std::uint64_t value = 0;

        /// @brief Returns the `TypeId` of the type that has the given name.
        ///
        /// @param name The full name of the type, exactly as `type_name()` returns it. The function does not check whether the type exists.
        [[nodiscard]] static constexpr TypeId from_name(StringView name) noexcept { return TypeId{fnv1a64(name)}; }

        [[nodiscard]] constexpr bool is_null() const noexcept { return value == 0; }

        constexpr bool operator==(const TypeId&) const noexcept = default;
        constexpr auto operator<=>(const TypeId&) const noexcept = default;
    };

    /// @brief Hashes a `TypeId` used as a key in `std::unordered_map` and similar containers.
    ///
    /// `std::hash` does not support `TypeId`, so pass this type to the container, as in `std::unordered_map<TypeId, int, TypeIdHash>`.
    struct TypeIdHash {
        [[nodiscard]] constexpr std::size_t operator()(TypeId id) const noexcept { return static_cast<std::size_t>(id.value); }
    };

    /// @brief Returns the `TypeId` of `T`.
    ///
    /// References and top-level `const` and `volatile` are ignored, so `const Position&` has the same `TypeId` as `Position`.
    template<typename T>
    [[nodiscard]] consteval TypeId type_id_of() noexcept {
        return TypeId::from_name(type_name<T>());
    }
}
