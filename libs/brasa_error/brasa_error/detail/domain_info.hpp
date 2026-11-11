#pragma once

/**
 * @file domain_info.hpp
 * @brief Names type-erased errors through compile-time domain metadata.
 */

#include <brasa_core/nameof.hpp>
#include <brasa_error/detail/domain.hpp>

#include <concepts>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace brasa::err {
    /// @brief Identity, names and capture policy shared by every error of one domain.
    ///
    /// Compare domains by id. Different modules may hold separate instances.
    struct DomainInfo {
        std::uint64_t id;
        std::string_view name;
        /// @brief Returns an empty view for codes without a known name.
        std::string_view (*code_name)(std::uint32_t code) noexcept;
        bool capture_origin_trace;
    };
}

namespace brasa::err::detail {
    template<typename E>
    concept HasDomainName = requires {
        { domain_traits<E>::name } -> std::convertible_to<std::string_view>;
    };

    template<typename E>
    concept HasCodeName = requires(E code) {
        { domain_traits<E>::code_name(code) } -> std::convertible_to<std::string_view>;
    };

    template<typename E>
    concept HasCaptureSetting = requires {
        { domain_traits<E>::capture_origin_trace } -> std::convertible_to<bool>;
    };

    template<ErrorDomain E>
    consteval std::string_view domain_name() {
        if constexpr (HasDomainName<E>)
            return std::string_view(domain_traits<E>::name);
        else
            return nameof::nameof_short_type<std::remove_cvref_t<E>>();
    }

    template<ErrorDomain E>
    consteval bool captures_trace() {
        if constexpr (HasCaptureSetting<E>)
            return static_cast<bool>(domain_traits<E>::capture_origin_trace);
        else
            return true;
    }

    template<ErrorDomain E>
    std::string_view code_name(std::uint32_t code) noexcept {
        const auto value = static_cast<E>(code);
        if constexpr (HasCodeName<E>)
            return std::string_view(domain_traits<E>::code_name(value));
        else if constexpr (nameof::detail::count_v<E> > 0)
            return nameof::nameof_enum(value);
        else
            return {};
    }

    template<ErrorDomain E>
    inline constexpr DomainInfo domain_info_v{domain_id<E>(), domain_name<E>(), &code_name<E>, captures_trace<E>()};
}

namespace brasa::err {
    /// @brief Returns the shared metadata for errors created from a code of `E`.
    /// @note Reflection names codes up to 128. Larger codes need `domain_traits<E>::code_name` or are reported by number.
    template<ErrorDomain E>
    [[nodiscard]] constexpr const DomainInfo& domain_info() noexcept {
        return detail::domain_info_v<E>;
    }
}
