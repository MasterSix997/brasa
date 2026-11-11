#pragma once

/**
 * @file group.hpp
 * @brief Combines the domains an API may return as failures.
 */

#include <brasa_core/meta/type_list.hpp>
#include <brasa_error/detail/domain.hpp>

#include <type_traits>

namespace brasa::err {
    template<typename... Parts>
    class Group;
}

namespace brasa::err::detail {
    template<typename T>
    struct flatten {
        static_assert(ErrorDomain<T>, "Group members must be unsigned scoped enum domains or Groups");
        using type = core::meta::TypeList<T>;
    };

    template<typename... Parts>
    struct flatten<Group<Parts...>> {
        using type = core::meta::concat_all_t<typename flatten<Parts>::type...>;
    };

    template<typename List>
    struct unique;

    template<>
    struct unique<core::meta::TypeList<>> {
        using type = core::meta::TypeList<>;
    };

    template<typename T, typename... Rest>
    struct unique<core::meta::TypeList<T, Rest...>> {
        using tail = typename unique<core::meta::TypeList<Rest...>>::type;
        using type = std::conditional_t<core::meta::contains_v<tail, T>, tail, core::meta::push_front_t<tail, T>>;
    };

    template<typename List>
    struct unique_ids;

    template<>
    struct unique_ids<core::meta::TypeList<>> : std::true_type {};

    template<typename T, typename... Rest>
    struct unique_ids<core::meta::TypeList<T, Rest...>>
        : std::bool_constant<((domain_id<T>() != domain_id<Rest>()) && ...) && unique_ids<core::meta::TypeList<Rest...>>::value> {};

    template<typename T>
    struct is_group : std::false_type {};

    template<typename... Parts>
    struct is_group<Group<Parts...>> : std::true_type {};

    template<typename Source, typename Target>
    struct subset;

    template<typename... Domains, typename Target>
    struct subset<core::meta::TypeList<Domains...>, Target> : std::bool_constant<(core::meta::contains_v<Target, Domains> && ...)> {};
}

namespace brasa::err {
    /// @brief Declares the error domains allowed by an Error or Result.
    ///
    /// Nesting lets an API combine the failures of its dependencies, and repeating a domain changes nothing.
    /// Groups that allow the same failures can still be different C++ types.
    /// Two domains with the same ID are rejected, whether from a hash collision or a reused `stable_key`.
    ///
    /// @code
    /// enum class FileError : std::uint8_t { NotFound, PermissionDenied };
    /// enum class ParseError : std::uint8_t { InvalidSyntax };
    /// using FileErrors = Group<FileError>;
    /// using LoadErrors = Group<FileErrors, ParseError, FileError>;
    /// @endcode
    template<typename... Parts>
    class Group {
    public:
        /// @brief The flattened domains without repeats, each at its last occurrence in the expanded group.
        using domains = typename detail::unique<typename detail::flatten<Group<Parts...>>::type>::type;
        static_assert(detail::unique_ids<domains>::value, "Group contains colliding domain IDs");
    };

    /// @brief Common constraint for the domain parameter of Error and Result.
    template<typename Spec>
    concept ErrorSpec = ErrorDomain<Spec> || (detail::is_group<Spec>::value && requires { typename Spec::domains; });

    /// @brief Uniform domain list for code accepting either a single domain or a group.
    template<ErrorSpec Spec>
    using domains_of = typename detail::unique<typename detail::flatten<Spec>::type>::type;

    /// @brief Every failure Source allows is also allowed by Target, so errors and results can move from one to the other.
    ///
    /// Specifications that allow the same domains widen both ways, even when their C++ types differ.
    ///
    /// @code
    /// static_assert(WidensTo<FileError, Group<FileError, ParseError>>);
    /// static_assert(!WidensTo<Group<FileError, ParseError>, FileError>);
    /// static_assert(WidensTo<Group<FileError>, FileError>);
    /// @endcode
    template<typename Source, typename Target>
    concept WidensTo = ErrorSpec<Source> && ErrorSpec<Target>
        && detail::subset<domains_of<Source>, domains_of<Target>>::value;
}
