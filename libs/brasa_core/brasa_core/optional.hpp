#pragma once

#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/failure.hpp>
#include <brasa_core/type/relocatable.hpp>

#include <concepts>
#include <new>
#include <type_traits>
#include <utility>

namespace brasa {
    /// @brief Type of `none`.
    struct None {};

    /// @brief Represents an empty `Optional`.
    ///
    /// Assigning it to an `Optional` destroys the value.
    inline constexpr None none{};

    /// @brief Holds a value of type `T`, or no value.
    ///
    /// The value is stored inside the `Optional`, without allocating memory.
    /// A default-constructed `Optional` is empty, and so is one whose bytes are all zero.
    ///
    /// Moving an `Optional` moves the value but does not leave the source empty.
    /// The source keeps the moved-from value, and its `has_value()` still returns `true`. Call `reset()` to make it empty.
    ///
    /// `T` cannot be a reference. For an optional reference, use a pointer.
    template<typename T>
    class Optional {
        static_assert(std::is_object_v<T> && !std::is_array_v<T> && !std::is_const_v<T>, "Optional holds a non-const object");
        static_assert(!std::is_same_v<T, None>, "None already means an empty Optional");

        // If `T` is trivially copyable, the `Optional` must be too, so each special member function has a defaulted version for that case.
        static constexpr bool TRIVIAL_DESTROY = std::is_trivially_destructible_v<T>;
        static constexpr bool TRIVIAL_COPY = std::is_trivially_copy_constructible_v<T>;
        static constexpr bool TRIVIAL_MOVE = std::is_trivially_move_constructible_v<T>;
        static constexpr bool TRIVIAL_COPY_ASSIGN = TRIVIAL_DESTROY && TRIVIAL_COPY && std::is_trivially_copy_assignable_v<T>;
        static constexpr bool TRIVIAL_MOVE_ASSIGN = TRIVIAL_DESTROY && TRIVIAL_MOVE && std::is_trivially_move_assignable_v<T>;

    public:
        constexpr Optional() noexcept
            : m_empty{} {}

        constexpr Optional(None) noexcept
            : m_empty{} {}

        constexpr Optional(const T& value) noexcept(std::is_nothrow_copy_constructible_v<T>)
            requires std::is_copy_constructible_v<T>
            : m_value(value)
            , m_engaged(true) {}

        constexpr Optional(T&& value) noexcept(std::is_nothrow_move_constructible_v<T>)
            : m_value(std::move(value))
            , m_engaged(true) {}

        Optional(const Optional&)
            requires TRIVIAL_COPY
        = default;

        Optional(const Optional& other) noexcept(std::is_nothrow_copy_constructible_v<T>)
            requires(std::is_copy_constructible_v<T> && !TRIVIAL_COPY)
            : m_empty{} {
            if (other.m_engaged)
                construct(other.m_value);
        }

        Optional(Optional&&)
            requires TRIVIAL_MOVE
        = default;

        Optional(Optional&& other) noexcept(std::is_nothrow_move_constructible_v<T>)
            requires(!TRIVIAL_MOVE)
            : m_empty{} {
            if (other.m_engaged)
                construct(std::move(other.m_value));
        }

        Optional& operator=(const Optional&)
            requires TRIVIAL_COPY_ASSIGN
        = default;

        Optional& operator=(const Optional& other) noexcept(std::is_nothrow_copy_constructible_v<T> && std::is_nothrow_copy_assignable_v<T>)
            requires(std::is_copy_constructible_v<T> && std::is_copy_assignable_v<T> && !TRIVIAL_COPY_ASSIGN)
        {
            assign(other, other.m_value);
            return *this;
        }

        Optional& operator=(Optional&&)
            requires TRIVIAL_MOVE_ASSIGN
        = default;

        Optional& operator=(Optional&& other) noexcept(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T>)
            requires(!TRIVIAL_MOVE_ASSIGN)
        {
            assign(other, std::move(other.m_value));
            return *this;
        }

        ~Optional()
            requires TRIVIAL_DESTROY
        = default;

        ~Optional()
            requires(!TRIVIAL_DESTROY)
        {
            reset();
        }

        [[nodiscard]] constexpr bool has_value() const noexcept { return m_engaged; }

        [[nodiscard]] constexpr explicit operator bool() const noexcept { return m_engaged; }

        /// @pre The `Optional` holds a value.
        [[nodiscard]] constexpr T& value() noexcept {
            BRASA_PRECONDITION(m_engaged, "optional is empty");
            return m_value;
        }

        /// @pre The `Optional` holds a value.
        [[nodiscard]] constexpr const T& value() const noexcept {
            BRASA_PRECONDITION(m_engaged, "optional is empty");
            return m_value;
        }

        /// @pre The `Optional` holds a value.
        [[nodiscard]] constexpr T& operator*() noexcept { return value(); }

        /// @pre The `Optional` holds a value.
        [[nodiscard]] constexpr const T& operator*() const noexcept { return value(); }

        /// @pre The `Optional` holds a value.
        [[nodiscard]] constexpr T* operator->() noexcept { return &value(); }

        /// @pre The `Optional` holds a value.
        [[nodiscard]] constexpr const T* operator->() const noexcept { return &value(); }

        /// @brief Returns a copy of the value, or `fallback` if the `Optional` is empty.
        ///
        /// `T` must have a copy constructor, so this function cannot be used with a type that has only `copy()`, such as `String`.
        [[nodiscard]] constexpr T value_or(T fallback) const {
            if (m_engaged)
                return m_value;

            return fallback;
        }

        /// @brief Returns a copy of the `Optional` and of its value.
        ///
        /// The value is copied with its copy constructor or, if it has none, with its own `copy()`.
        /// An `Optional` of a type with only `copy()`, such as `String`, has no copy constructor and is copied through this function.
        [[nodiscard]] Optional copy() const
            requires CopyableElement<T>
        {
            if (!m_engaged)
                return none;

            return detail::copy_element(m_value);
        }

        /// @brief Destroys the current value, if any, and constructs a new one in its place.
        ///
        /// If the constructor throws, the `Optional` is left empty and the exception propagates.
        ///
        /// @param args Arguments forwarded to the constructor of `T`.
        /// @return The new value.
        /// @pre `args` do not refer to the current value, which is destroyed before the new one is constructed.
        /// @note Invalidates: pointers and references to the current value.
        template<typename... Args>
            requires std::is_constructible_v<T, Args&&...>
        T& emplace(Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args&&...>) {
            reset();
            construct(std::forward<Args>(args)...);
            return m_value;
        }

        constexpr void reset() noexcept {
            if (!m_engaged)
                return;

            m_engaged = false;
            if constexpr (!TRIVIAL_DESTROY)
                m_value.~T();
        }

    private:
        template<typename... Args>
        void construct(Args&&... args) {
            // SAFETY: the optional is empty, so no object lives in the storage of `m_value`.
            ::new (static_cast<void*>(&m_value)) T(std::forward<Args>(args)...);
            m_engaged = true;
        }

        // `value` refers to `other.m_value`, so it can be used only if `other` holds a value.
        template<typename Value>
        void assign(const Optional& other, Value&& value) {
            if (!other.m_engaged)
                reset();
            else if (m_engaged)
                m_value = std::forward<Value>(value);
            else
                construct(std::forward<Value>(value));
        }

        union {
            None m_empty;
            T m_value;
        };

        bool m_engaged = false;
    };

    template<typename T>
    struct is_trivially_relocatable<Optional<T>> : std::bool_constant<is_trivially_relocatable_v<T>> {};

    namespace detail {
        template<typename T>
        inline constexpr bool IS_OPTIONAL = false;

        template<typename T>
        inline constexpr bool IS_OPTIONAL<Optional<T>> = true;

        template<typename Left, typename Right>
        concept EqualityComparable = requires(const Left& left, const Right& right) {
            { left == right } -> std::convertible_to<bool>;
        };
    }

    /// @brief Returns `true` if both are empty, or if both hold values and the values are equal.
    template<typename Left, typename Right>
        requires detail::EqualityComparable<Left, Right>
    [[nodiscard]] constexpr bool operator==(const Optional<Left>& left, const Optional<Right>& right) {
        if (!left.has_value() || !right.has_value())
            return left.has_value() == right.has_value();

        return *left == *right;
    }

    /// @brief Returns `true` if the `Optional` holds a value equal to `value`.
    ///
    /// An empty `Optional` is different from every value.
    template<typename T, typename Value>
        requires(!detail::IS_OPTIONAL<Value> && !std::is_same_v<Value, None> && detail::EqualityComparable<T, Value>)
    [[nodiscard]] constexpr bool operator==(const Optional<T>& optional, const Value& value) {
        return optional.has_value() && *optional == value;
    }

    template<typename T>
    [[nodiscard]] constexpr bool operator==(const Optional<T>& optional, None) noexcept {
        return !optional.has_value();
    }
}
