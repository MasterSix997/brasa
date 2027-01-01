#pragma once

#include <brasa_core/c/vector.h>
#include <brasa_core/type/relocatable.hpp>

#include <concepts>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>

namespace brasa {
    /// @brief Tells whether an object of type `T` whose bytes are all zero is the same as a default-constructed one.
    ///
    /// For these types, the functions of `brasa_vector_t` construct elements by filling them with zeros, without calling the constructor.
    ///
    /// True by default for arithmetic types, enumerations and pointers to objects or functions.
    /// Specialize it as `std::true_type` for another type whose default constructor only produces zeros, as `Vector` does.
    /// A type that contains a pointer to member is not one of them, because the null value of that pointer can have non-zero bytes.
    ///
    /// Read the value through `is_zero_constructible_v`, which also accepts `const` types.
    template<typename T>
    struct is_zero_constructible : std::bool_constant<std::is_arithmetic_v<T> || std::is_enum_v<T> || std::is_pointer_v<T>> {};

    /// @brief Reads `is_zero_constructible` for `T`, ignoring `const` and `volatile`.
    template<typename T>
    inline constexpr bool is_zero_constructible_v = is_zero_constructible<std::remove_cv_t<T>>::value;

    /// @brief Accepts a type with a copy constructor or with a `copy()` function that returns a `T`.
    ///
    /// Containers such as `Vector` have only `copy()`. If a type has both, containers use the copy constructor.
    template<typename T>
    concept CopyableElement = std::is_copy_constructible_v<T> || requires(const T& value) {
        { value.copy() } -> std::same_as<T>;
    };

    namespace detail {
        template<typename T>
        inline constexpr bool IS_BITWISE_COPYABLE = std::is_trivially_copyable_v<T> && std::is_copy_constructible_v<T>;

        template<CopyableElement T>
        inline constexpr bool IS_NOTHROW_COPYABLE = [] {
            if constexpr (std::is_copy_constructible_v<T>)
                return std::is_nothrow_copy_constructible_v<T>;
            else
                return noexcept(std::declval<const T&>().copy());
        }();

        template<CopyableElement T>
        T copy_element(const T& value) noexcept(IS_NOTHROW_COPYABLE<T>) {
            if constexpr (std::is_copy_constructible_v<T>)
                return T(value);
            else
                return value.copy();
        }

        // SAFETY: the callers pass uninitialized storage with the size and alignment of `T`.
        template<CopyableElement T>
        T* construct_copy(void* storage, const T& value) noexcept(IS_NOTHROW_COPYABLE<T>) {
            return ::new (storage) T(copy_element(value));
        }

        template<typename T>
        void destroy_elements(T* elements, std::uint32_t count) noexcept {
            if constexpr (!std::is_trivially_destructible_v<T>) {
                for (std::uint32_t index = 0; index < count; ++index)
                    elements[index].~T();
            }
        }

        /// Callbacks of `brasa_element_ops_t` for `T`. They are `noexcept` because the C functions cannot handle exceptions.
        template<typename T>
        struct ElementFunctions {
            static void construct(void* elements, std::uint32_t count, void*) noexcept {
                for (std::uint32_t index = 0; index < count; ++index)
                    ::new (static_cast<T*>(elements) + index) T();
            }

            static void destroy(void* elements, std::uint32_t count, void*) noexcept { destroy_elements(static_cast<T*>(elements), count); }

            static void copy(void* destination, const void* source, std::uint32_t count, void*) noexcept {
                for (std::uint32_t index = 0; index < count; ++index)
                    construct_copy(static_cast<T*>(destination) + index, static_cast<const T*>(source)[index]);
            }
        };

        template<typename T>
        consteval brasa_element_ops_t make_element_ops() noexcept {
            brasa_element_ops_t ops = {};
            ops.size = sizeof(T);
            ops.alignment = alignof(T);
            if constexpr (is_zero_constructible_v<T>)
                ops.flags |= BRASA_ELEMENT_ZERO_CONSTRUCT;
            else if constexpr (std::is_default_constructible_v<T>)
                ops.construct = &ElementFunctions<T>::construct;

            if constexpr (std::is_trivially_destructible_v<T>)
                ops.flags |= BRASA_ELEMENT_NO_DESTRUCTOR;
            else
                ops.destroy = &ElementFunctions<T>::destroy;

            if constexpr (IS_BITWISE_COPYABLE<T>)
                ops.flags |= BRASA_ELEMENT_BITWISE_COPY;
            else if constexpr (CopyableElement<T>)
                ops.copy = &ElementFunctions<T>::copy;

            return ops;
        }

        template<typename T>
        inline constexpr brasa_element_ops_t ELEMENT_OPS = make_element_ops<T>();
    }

    /// @brief Returns the description of `T` that the functions of `brasa_vector_t` receive.
    ///
    /// If `T` has no default constructor, `brasa_vector_push()`, `brasa_vector_insert()` and `brasa_vector_resize()` cannot add elements.
    /// If `T` cannot be copied, `brasa_vector_copy()` cannot be used.
    ///
    /// @return A reference to a constant, valid for as long as the program or library that contains it is loaded.
    /// @warning If a constructor or `copy()` of `T` throws during a call to these functions, `std::terminate()` is called.
    template<typename T>
    [[nodiscard]] constexpr const brasa_element_ops_t& element_ops() noexcept {
        static_assert(is_trivially_relocatable_v<T>, "the element type must be trivially relocatable");
        static_assert(static_cast<std::uint32_t>(sizeof(T)) == sizeof(T), "the element type is too large");
        return detail::ELEMENT_OPS<T>;
    }
}
