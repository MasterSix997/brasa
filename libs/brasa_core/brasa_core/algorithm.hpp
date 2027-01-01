#pragma once

/**
 * @file algorithm.hpp
 * @brief Searches, sorts and compares contiguous sequences.
 *
 * The functions accept `Vector`, `Span`, arrays and any other type that converts to a `Span`.
 * Positions are indices, which can be passed directly to `insert()` and `erase()`.
 */
#include <brasa_core/container/detail/sort.hpp>
#include <brasa_core/failure.hpp>
#include <brasa_core/span.hpp>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace brasa {
    /// @brief Compares two values with `<`.
    ///
    /// It is the default order of `sort()`, `is_sorted()` and the searches in sorted sequences.
    struct DefaultLess {
        template<typename First, typename Second>
        [[nodiscard]] constexpr bool operator()(const First& first, const Second& second) const {
            return first < second;
        }
    };

    namespace detail {
        template<typename Range>
        struct ElementOf {
            using Type = std::remove_pointer_t<decltype(std::declval<Range&>().data())>;
        };

        template<typename T, std::size_t N>
        struct ElementOf<T[N]> {
            using Type = T;
        };

        template<typename Range>
        using ElementOfT = typename ElementOf<std::remove_reference_t<Range>>::Type;

        /// Accepts a type whose elements can be read through a `Span`.
        template<typename Range>
        concept ReadableRange = std::is_convertible_v<const Range&, Span<const ElementOfT<const Range>>>;

        /// Accepts a type whose elements can be written through a `Span`. Rejects temporary containers, because the result would be lost.
        template<typename Range>
        concept WritableRange = !std::is_const_v<ElementOfT<Range>> && std::is_convertible_v<Range, Span<ElementOfT<Range>>>;

        template<typename Range>
        constexpr Span<const ElementOfT<const Range>> read_span(const Range& values) noexcept {
            return values;
        }

        template<typename Range, typename Value>
        concept HasElementEqualTo = requires(const ElementOfT<const Range>& element, const Value& value) {
            { element == value } -> std::convertible_to<bool>;
        };
    }

    /// @brief Finds the first element equal to `value`.
    ///
    /// @return The index of the element, or `npos` if there is none.
    template<detail::ReadableRange Range, typename Value>
        requires detail::HasElementEqualTo<Range, Value>
    [[nodiscard]] constexpr std::uint32_t index_of(const Range& values, const Value& value) {
        const auto elements = detail::read_span(values);
        const auto* const data = elements.data();
        for (std::uint32_t index = 0; index < elements.size(); ++index) {
            if (data[index] == value)
                return index;
        }

        return npos;
    }

    /// @brief Returns whether any element is equal to `value`.
    template<detail::ReadableRange Range, typename Value>
        requires detail::HasElementEqualTo<Range, Value>
    [[nodiscard]] constexpr bool contains(const Range& values, const Value& value) {
        return index_of(values, value) != npos;
    }

    /// @brief Finds the first element for which `predicate` returns `true`.
    ///
    /// @param values The sequence to search.
    /// @param predicate Receives a `const` reference to each element, in order. It is not called again after returning `true`.
    /// @return The index of the element, or `npos` if there is none.
    template<detail::ReadableRange Range, typename Predicate>
    [[nodiscard]] constexpr std::uint32_t find_if(const Range& values, Predicate predicate) {
        const auto elements = detail::read_span(values);
        const auto* const data = elements.data();
        for (std::uint32_t index = 0; index < elements.size(); ++index) {
            if (static_cast<bool>(predicate(data[index])))
                return index;
        }

        return npos;
    }

    /// @brief Returns whether `predicate` returns `true` for at least one element.
    ///
    /// Stops at the first element for which it returns `true`.
    ///
    /// @return `false` if the sequence is empty.
    template<detail::ReadableRange Range, typename Predicate>
    [[nodiscard]] constexpr bool any_of(const Range& values, Predicate predicate) {
        return find_if(values, std::move(predicate)) != npos;
    }

    /// @brief Returns whether `predicate` returns `true` for all elements.
    ///
    /// Stops at the first element for which it returns `false`.
    ///
    /// @return `true` if the sequence is empty.
    template<detail::ReadableRange Range, typename Predicate>
    [[nodiscard]] constexpr bool all_of(const Range& values, Predicate predicate) {
        return find_if(values, [&predicate](const auto& element) { return !static_cast<bool>(predicate(element)); }) == npos;
    }

    /// @brief Returns whether two sequences have the same size and equal elements in the same order.
    template<detail::ReadableRange First, detail::ReadableRange Second>
        requires detail::HasElementEqualTo<First, detail::ElementOfT<const Second>>
    [[nodiscard]] constexpr bool equal(const First& first, const Second& second) {
        const auto left = detail::read_span(first);
        const auto right = detail::read_span(second);
        if (left.size() != right.size())
            return false;

        const auto* const left_data = left.data();
        const auto* const right_data = right.data();
        for (std::uint32_t index = 0; index < left.size(); ++index) {
            if (!static_cast<bool>(left_data[index] == right_data[index]))
                return false;
        }

        return true;
    }

    /// @brief Finds the first element that is not less than `value`.
    ///
    /// Inserting `value` at the returned index keeps the sequence sorted and places it before the elements equal to it.
    ///
    /// @param values The sequence to search.
    /// @param value The value to compare with the elements. Can have another type if `less` accepts it.
    /// @param less Called as `less(element, value)`. Returns whether its first argument comes before the second one.
    /// @return The index of the element, or the size of the sequence if all elements are less than `value`.
    /// @pre `values` is sorted by `less`.
    template<detail::ReadableRange Range, typename Value, typename Less = DefaultLess>
    [[nodiscard]] constexpr std::uint32_t lower_bound(const Range& values, const Value& value, Less less = {}) {
        const auto elements = detail::read_span(values);
        return detail::partition_point(elements.data(), elements.size(), [&](const auto& element) {
            return static_cast<bool>(less(element, value));
        });
    }

    /// @brief Finds the first element greater than `value`.
    ///
    /// Inserting `value` at the returned index keeps the sequence sorted and places it after the elements equal to it.
    ///
    /// @param values The sequence to search.
    /// @param value The value to compare with the elements. Can have another type if `less` accepts it.
    /// @param less Called as `less(value, element)`. Returns whether its first argument comes before the second one.
    /// @return The index of the element, or the size of the sequence if no element is greater than `value`.
    /// @pre `values` is sorted by `less`.
    template<detail::ReadableRange Range, typename Value, typename Less = DefaultLess>
    [[nodiscard]] constexpr std::uint32_t upper_bound(const Range& values, const Value& value, Less less = {}) {
        const auto elements = detail::read_span(values);
        return detail::partition_point(elements.data(), elements.size(), [&](const auto& element) {
            return !static_cast<bool>(less(value, element));
        });
    }

    /// @brief Returns whether a sorted sequence has an element equal to `value`.
    ///
    /// Two values are equal if neither is less than the other. To also get the position, use `lower_bound()`.
    ///
    /// @param values The sequence to search.
    /// @param value The value to look for. Can have another type if `less` accepts it.
    /// @param less Called as `less(element, value)` and `less(value, element)`.
    /// Returns whether its first argument comes before the second one.
    /// @pre `values` is sorted by `less`.
    template<detail::ReadableRange Range, typename Value, typename Less = DefaultLess>
    [[nodiscard]] constexpr bool binary_search(const Range& values, const Value& value, Less less = {}) {
        const auto elements = detail::read_span(values);
        const std::uint32_t index = detail::partition_point(elements.data(), elements.size(), [&](const auto& element) {
            return static_cast<bool>(less(element, value));
        });
        return index != elements.size() && !static_cast<bool>(less(value, elements.data()[index]));
    }

    /// @brief Sorts the elements in the order defined by `less`, ascending by default.
    ///
    /// The sort is not stable, so equal elements can change their relative order.
    /// The same input always gives the same result, on all platforms.
    ///
    /// @param values The sequence to sort.
    /// @param less Returns whether its first argument comes before the second one.
    /// @pre `less` is a strict weak ordering, as required by `std::sort()`. For example, `<` is valid for integers, but `<=` is not.
    /// @note Cost: O(n log n) comparisons in the worst case, and O(n) if the elements are already sorted and all different.
    /// Does not allocate memory.
    /// @warning If `less` or a move of an element throws, the order of the elements is unspecified and one of them can be lost.
    template<detail::WritableRange Range, typename Less = DefaultLess>
    constexpr void sort(Range&& values, Less less = {}) {
        const Span<detail::ElementOfT<Range>> elements = std::forward<Range>(values);
        detail::sort_elements(elements.data(), elements.size(), less);
    }

    /// @brief Returns whether the elements are in the order defined by `less`, ascending by default.
    ///
    /// Equal elements count as sorted.
    ///
    /// @param values The sequence to check.
    /// @param less Returns whether its first argument comes before the second one.
    template<detail::ReadableRange Range, typename Less = DefaultLess>
    [[nodiscard]] constexpr bool is_sorted(const Range& values, Less less = {}) {
        const auto elements = detail::read_span(values);
        const auto* const data = elements.data();
        for (std::uint32_t index = 1; index < elements.size(); ++index) {
            if (static_cast<bool>(less(data[index], data[index - 1])))
                return false;
        }

        return true;
    }

    template<detail::WritableRange Range, typename Value>
        requires std::is_assignable_v<detail::ElementOfT<Range>&, const Value&>
    constexpr void fill(Range&& values, const Value& value) {
        const Span<detail::ElementOfT<Range>> elements = std::forward<Range>(values);
        for (auto& element: elements)
            element = value;
    }

    template<detail::WritableRange Range>
    constexpr void reverse(Range&& values) {
        const Span<detail::ElementOfT<Range>> elements = std::forward<Range>(values);
        auto* const data = elements.data();
        const std::uint32_t size = elements.size();
        for (std::uint32_t index = 0; index < size / 2; ++index)
            std::swap(data[index], data[size - 1 - index]);
    }

    /// @brief Returns the smaller of two values.
    ///
    /// @return `a` if the values are equal.
    /// @warning The result is a reference to one of the arguments.
    /// If that argument is a temporary, such as a literal, the reference is valid only until the end of the full expression.
    template<typename T>
    [[nodiscard]] constexpr const T& min(const T& a, const T& b) {
        return b < a ? b : a;
    }

    /// @brief Returns the larger of two values.
    ///
    /// @return `a` if the values are equal.
    /// @warning The result is a reference to one of the arguments.
    /// If that argument is a temporary, such as a literal, the reference is valid only until the end of the full expression.
    template<typename T>
    [[nodiscard]] constexpr const T& max(const T& a, const T& b) {
        return a < b ? b : a;
    }

    /// @brief Limits `value` to the range from `low` to `high`, including both.
    ///
    /// @return `value` if it is within the range, or the nearest limit otherwise.
    /// @pre `low` is not greater than `high`.
    /// @warning The result is a reference to one of the arguments.
    /// If that argument is a temporary, such as a literal, the reference is valid only until the end of the full expression.
    template<typename T>
    [[nodiscard]] constexpr const T& clamp(const T& value, const T& low, const T& high) {
        BRASA_PRECONDITION(!(high < low), "clamp limits are reversed");
        return value < low ? low : high < value ? high : value;
    }
}
