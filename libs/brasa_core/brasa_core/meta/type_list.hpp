#pragma once

#include <cstddef>
#include <type_traits>

namespace brasa::core::meta {
    template<typename...>
    struct TypeList {};

    template<typename>
    struct is_type_list : std::false_type {};

    template<typename... Ts>
    struct is_type_list<TypeList<Ts...>> : std::true_type {};

    // Head
    template<typename>
    struct head;

    template<typename Head, typename... Tail>
    struct head<TypeList<Head, Tail...>> {
        using type = Head;
    };

    template<typename T>
    using head_t = typename head<T>::type;

    // Tail
    template<typename>
    struct tail;

    template<typename Head, typename... Tail>
    struct tail<TypeList<Head, Tail...>> {
        using type = TypeList<Tail...>;
    };

    template<typename T>
    using tail_t = typename tail<T>::type;

    // Size
    template<typename>
    struct size;

    template<typename... Ts>
    struct size<TypeList<Ts...>> : std::integral_constant<std::size_t, sizeof...(Ts)> {};

    template<typename List>
    inline constexpr std::size_t size_v = size<List>::value;

    // Is empty
    template<typename List>
    struct is_empty : std::bool_constant<size_v<List> == 0> {};

    // Push front
    template<typename List, typename T> struct push_front;

    template<typename... Ts, typename T>
    struct push_front<TypeList<Ts...>, T> {
        using type = TypeList<T, Ts...>;
    };

    template<typename List, typename T>
    using push_front_t = typename push_front<List, T>::type;

    // Push back
    template<typename List, typename T> struct push_back;

    template<typename... Ts, typename T>
    struct push_back<TypeList<Ts...>, T> {
        using type = TypeList<Ts..., T>;
    };

    template<typename List, typename T>
    using push_back_t = typename push_back<List, T>::type;

    // Concat
    template<typename A, typename B> struct concat;

    template<typename... A, typename... B>
    struct concat<TypeList<A...>, TypeList<B...>> {
        using type = TypeList<A..., B...>;
    };

    template<typename ListA, typename ListB>
    using concat_t = typename concat<ListA, ListB>::type;

    // Concat All
    template<typename... Lists> struct concat_all;
    template<typename L> struct concat_all<L> { using type = L; }; // base case: single list
    template<> struct concat_all<> { using type = TypeList<>; };

    template<typename L1, typename L2, typename... Rest> // recursive case
    struct concat_all<L1, L2, Rest...> {
        using type = typename concat_all<
            concat_t<L1, L2>,
            Rest...
        >::type;
    };

    template<typename... Lists>
    using concat_all_t = typename concat_all<Lists...>::type;

    // Contains
    template<typename List, typename T> struct contains;
    template<typename... Ts, typename T>
    struct contains<TypeList<Ts...>, T>
        : std::bool_constant<(std::is_same_v<Ts, T> || ...)> {};

    template<typename List, typename T>
    inline constexpr bool contains_v = contains<List, T>::value;

    // Intersect
    template<typename A, typename B> struct intersect;
    template<typename B> struct intersect<TypeList<>, B> { using type = TypeList<>; };

    template<typename Head, typename... Tail, typename B>
    struct intersect<TypeList<Head, Tail...>, B> {
    private:
        using TailResult = intersect<TypeList<Tail...>, B>::type;

    public:
        using type = std::conditional_t<
            contains<B, Head>::value,
            typename push_back<TailResult, Head>::type,
            TailResult
        >;
    };

    template<typename A, typename B>
    using intersect_t = typename intersect<A, B>::type;

    // Has duplicates
    template<typename> struct has_duplicates;
    template<> struct has_duplicates<TypeList<>> : std::false_type {};

    template<typename Head, typename... Tail>
    struct has_duplicates<TypeList<Head, Tail...>> :
        std::conditional_t<
            contains_v<TypeList<Tail...>, Head>,
            std::true_type,
            has_duplicates<TypeList<Tail...>>
        >{};

    template<typename List>
    inline constexpr bool has_duplicates_v = has_duplicates<List>::value;

    // Filter
    template<typename List, template<typename> typename Predicate> struct filter;
    template<template<typename> typename Predicate> struct filter<TypeList<>, Predicate> {
        using type = TypeList<>;
    };

    template<typename Head, typename... Tail, template<typename> typename Predicate>
    struct filter<TypeList<Head, Tail...>, Predicate> {
    private:
        using TailResult = filter<TypeList<Tail...>, Predicate>::type;
    public:
        using type = std::conditional_t<
            Predicate<Head>::value,
            typename push_front<TailResult, Head>::type,
            TailResult
        >;
    };

    template<typename List, template<typename> typename Predicate>
    using filter_t = typename filter<List, Predicate>::type;

    // Get type at
    template<std::size_t Index, typename List> struct get_type_at {
        static_assert(Index < size_v<List>, "Index out of bounds");
    };
    template<typename Head, typename... Tail>
    struct get_type_at<0, TypeList<Head, Tail...>> {
        using type = Head;
    };

    template<std::size_t Index, typename Head, typename... Tail>
    struct get_type_at<Index, TypeList<Head, Tail...>> {
        using type = get_type_at<Index - 1, TypeList<Tail...>>::type;
    };

    template<std::size_t Index, typename List>
    using get_type_at_t = typename get_type_at<Index, List>::type;
}
