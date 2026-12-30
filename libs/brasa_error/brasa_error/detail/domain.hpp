#pragma once

/**
 * @file domain.hpp
 * @brief Defines error-domain constraints and compile-time identities.
 */

#include <brasa_core/hash/fnv.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/type/type_name.hpp>

#include <concepts>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace brasa::err {
    /// @brief Customizes domain metadata. A specialization may declare any of these members.
    /// Declare the specialization before the first use that instantiates the domain metadata.
    ///
    /// - `stable_key`: hashed instead of the qualified type name, so the ID survives renames and moves.
    /// - `name`: shown in reports instead of the unqualified type name.
    /// - `code_name(code)`: names codes that reflection cannot reach, such as values above 128.
    /// - `capture_origin_trace = false`: skips stack capture for failures that are part of normal flow, such as a lookup that often misses.
    ///
    /// @code
    /// template<> struct domain_traits<FileError> {
    ///     static constexpr std::string_view stable_key = "my_game.file_error";
    ///     static constexpr std::string_view name = "File";
    /// };
    /// @endcode
    template<typename Domain>
    struct domain_traits {};

    /// @brief An `enum class` with an unsigned underlying type of at most 32 bits, listing the ways one thing can fail.
    ///
    /// @code
    /// enum class FileError : std::uint8_t { NotFound, PermissionDenied };
    /// @endcode
    template<typename E>
    concept ErrorDomain = std::is_enum_v<E> && requires {
        typename std::underlying_type<E>::type;
    } && !std::is_convertible_v<E, std::underlying_type_t<E>>
        && std::unsigned_integral<std::underlying_type_t<E>>
        && sizeof(std::underlying_type_t<E>) <= sizeof(std::uint32_t);
}

namespace brasa::err::detail {
    constexpr std::string_view to_std(StringView text) noexcept {
        return std::string_view(text.data(), text.size());
    }

    /// @brief The qualified name of `E`, such as `my_game::FileError`.
    template<typename E>
    consteval std::string_view compiler_type_key() {
        return to_std(type_name<E>());
    }

    template<typename E>
    concept HasStableKey = requires {
        { domain_traits<E>::stable_key } -> std::convertible_to<std::string_view>;
    };
}

namespace brasa::err {
    /// @brief Hashes stable_key, or the compiler's qualified type name, with FNV-1a.
    /// @note Without stable_key, renames, namespace changes and compiler differences can change the ID.
    /// Two domains with the same name in the anonymous namespaces of different files have the same ID. Give them a stable_key.
    template<ErrorDomain E>
    consteval std::uint64_t domain_id() {
        constexpr std::string_view key = [] {
            if constexpr (detail::HasStableKey<E>)
                return std::string_view(domain_traits<E>::stable_key);
            else
                return detail::compiler_type_key<E>();
        }();
        static_assert(!key.empty(), "error domain key must not be empty");
        return fnv1a64(key);
    }
}
