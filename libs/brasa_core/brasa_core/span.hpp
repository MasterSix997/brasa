#pragma once

#include <brasa_core/failure.hpp>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <type_traits>
#include <utility>

namespace brasa {
    /// @brief Value returned by the search functions of sequences and texts when nothing is found.
    inline constexpr std::uint32_t npos = UINT32_MAX;

    /// @brief Accepts a type with `size()` and a `data()` that returns a pointer to elements of type `T`.
    ///
    /// `T` can be more `const` than the elements. A container of a class derived from `T` is not accepted.
    template<typename Range, typename T>
    concept ContiguousOf = requires(Range& range) {
        { range.size() } -> std::convertible_to<std::size_t>;
        // A plain pointer conversion would also accept a derived class, whose elements can have another size.
        // Pointers to arrays convert only if the element type is the same or gains `const`.
        requires std::is_convertible_v<std::remove_pointer_t<decltype(range.data())>(*)[], T(*)[]>;
    };

    /// @brief Refers to a contiguous sequence of elements without owning them.
    ///
    /// Containers, arrays and other views convert to a `Span` implicitly, so a function can take a `Span` and accept all of them.
    /// Copying a `Span` does not copy the elements.
    /// A `const Span<T>` still allows writing to the elements. Use `Span<const T>` for read-only access.
    ///
    /// A default-constructed `Span` is empty and its `data()` is null.
    /// `Span<T>` has the same layout as `brasa_span_t` and converts to and from it with `std::bit_cast`.
    ///
    /// @pre The elements stay valid and at the same address while the `Span` is used.
    /// For example, a `Span` of a `std::vector` is no longer valid after the vector reallocates.
    /// @warning A `Span` of a temporary container or of an initializer list is valid only until the end of the full expression.
    /// It can be passed as an argument, but must not be stored.
    template<typename T>
    class Span {
    public:
        constexpr Span() noexcept = default;

        /// @param data The first element. Can be null if `count` is zero.
        /// @param count Number of elements, not bytes.
        /// @pre `data` points to at least `count` elements.
        constexpr Span(T* data, std::uint32_t count) noexcept
            : m_data(data)
            , m_count(count) {}

        /// @brief Refers to all elements of an array.
        ///
        /// For a string literal, this includes the null terminator.
        template<std::uint32_t N>
        constexpr Span(T (&array)[N]) noexcept
            : m_data(array)
            , m_count(N) {}

        /// @brief Refers to the elements of a container or of another view, such as `std::span`.
        ///
        /// A temporary container converts only to `Span<const T>`.
        /// A temporary view also converts to a `Span` of mutable elements, because it does not own them.
        ///
        /// @pre `range` has at most `UINT32_MAX` elements.
        /// @warning If `range` is a temporary container, the `Span` is valid only until the end of the full expression.
        template<typename Range>
        // A const container returns a pointer to const from `data()`, but a const view can still return a mutable one.
        // Checking `const Range` therefore rejects temporary containers and accepts temporary views.
            requires(!std::is_same_v<std::remove_cvref_t<Range>, Span>
                        && ContiguousOf<Range, T>
                        && (std::is_const_v<T> || std::is_lvalue_reference_v<Range> || ContiguousOf<const Range, T>))
        constexpr Span(Range&& range) noexcept
            : m_data(range.data())
            , m_count(static_cast<std::uint32_t>(range.size())) {
            BRASA_PRECONDITION(static_cast<std::size_t>(range.size()) <= UINT32_MAX, "range too large for a span");
        }

        // GCC warns that the span does not extend the lifetime of the list.
        // That is safe for a function argument, because the list lives until the end of the full expression.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Winit-list-lifetime"
#endif
        /// @brief Refers to the elements of an initializer list, so that a function can be called as `sum({7, 8})`.
        ///
        /// @warning The `Span` is valid only until the end of the full expression. Do not use this constructor to initialize a variable.
        constexpr Span(std::initializer_list<std::remove_const_t<T>> list) noexcept
            requires std::is_const_v<T>
            : m_data(list.begin())
            , m_count(static_cast<std::uint32_t>(list.size())) {}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

        [[nodiscard]] constexpr T* data() const noexcept { return m_data; }

        [[nodiscard]] constexpr std::uint32_t size() const noexcept { return m_count; }

        [[nodiscard]] constexpr bool empty() const noexcept { return m_count == 0; }

        // GCC warns about a reference taken from a temporary span. The elements do not belong to the span, so the reference stays valid.
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 13
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdangling-reference"
#endif
        /// @pre `index` is less than `size()`.
        [[nodiscard]] constexpr T& operator[](std::uint32_t index) const noexcept {
            BRASA_PRECONDITION(index < m_count, "span index out of range");
            return m_data[index];
        }

        /// @pre The `Span` is not empty.
        [[nodiscard]] constexpr T& front() const noexcept {
            BRASA_PRECONDITION(m_count != 0, "span is empty");
            return m_data[0];
        }

        /// @pre The `Span` is not empty.
        [[nodiscard]] constexpr T& back() const noexcept {
            BRASA_PRECONDITION(m_count != 0, "span is empty");
            return m_data[m_count - 1];
        }
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 13
#pragma GCC diagnostic pop
#endif

        [[nodiscard]] constexpr T* begin() const noexcept { return m_data; }

        [[nodiscard]] constexpr T* end() const noexcept { return m_data + m_count; }

        /// @brief Returns the first `count` elements.
        ///
        /// @pre `count` is at most `size()`.
        [[nodiscard]] constexpr Span first(std::uint32_t count) const noexcept {
            BRASA_PRECONDITION(count <= m_count, "span has fewer elements");
            return Span(m_data, count);
        }

        /// @brief Returns the last `count` elements, in their original order.
        ///
        /// @pre `count` is at most `size()`.
        [[nodiscard]] constexpr Span last(std::uint32_t count) const noexcept {
            BRASA_PRECONDITION(count <= m_count, "span has fewer elements");
            return Span(m_data + (m_count - count), count);
        }

        /// @brief Returns `count` elements, starting at `offset`.
        ///
        /// @pre `offset + count` is at most `size()`. Unlike in `StringView::substr()`, a larger `count` is not reduced to fit.
        [[nodiscard]] constexpr Span subspan(std::uint32_t offset, std::uint32_t count) const noexcept {
            BRASA_PRECONDITION(offset <= m_count && count <= m_count - offset, "span has fewer elements");
            return Span(m_data + offset, count);
        }

        /// @brief Returns the elements from `offset` to the end.
        ///
        /// @pre `offset` is at most `size()`.
        [[nodiscard]] constexpr Span subspan(std::uint32_t offset) const noexcept {
            BRASA_PRECONDITION(offset <= m_count, "span has fewer elements");
            return Span(m_data + offset, m_count - offset);
        }

    private:
        T* m_data = nullptr;
        std::uint32_t m_count = 0;
    };
}
