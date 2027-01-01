#pragma once

#include <brasa_core/c/vector.h>
#include <brasa_core/container/detail/vector_base.hpp>
#include <brasa_core/container/detail/vector_buffer.hpp>
#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/type/relocatable.hpp>

#include <cstdint>
#include <type_traits>
#include <utility>

namespace brasa {
    /// @brief Holds a sequence of elements in a block of memory that grows as needed.
    ///
    /// A default-constructed `Vector` is empty and uses the default allocator, and so does one whose bytes are all zero.
    /// Memory is allocated only when elements are added or `reserve()` is called.
    ///
    /// Copies are explicit, through `copy()`.
    /// Moving a `Vector` transfers its block and allocator without moving the elements, so pointers to them stay valid.
    /// The source is left empty, keeps its allocator and can be used again.
    ///
    /// The vector moves its elements by copying their bytes, without running move constructors or destructors.
    /// `T` must therefore be trivially relocatable, as declared by `is_trivially_relocatable`.
    /// `T` can be incomplete where the `Vector` is declared, so a struct can contain a `Vector` of itself.
    ///
    /// If an allocation fails, the vector reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
    /// `try_push_back()` and `try_reserve()` return `false` instead.
    ///
    /// If a constructor of `T` throws while elements are added, the vector keeps the elements it had and the exception propagates.
    /// The capacity can still increase.
    ///
    /// `Vector<T>` has the same layout as `brasa_vector_t`. `raw()` and `from_raw()` convert between them without copying.
    template<typename T>
    class Vector : public detail::VectorBase<Vector<T>, T> {
    public:
        constexpr Vector() noexcept = default;

        /// @brief Creates an empty vector that uses `allocator`.
        ///
        /// Does not allocate memory.
        ///
        /// @param allocator Allocates the memory of the elements. If null, the default allocator is used.
        /// @pre `allocator` outlives the vector, even if the elements are moved to another vector.
        explicit Vector(memory::Allocator* allocator) noexcept
            : m_raw{.data = nullptr, .count = 0, .capacity = 0, .allocator = allocator != nullptr ? allocator->c() : nullptr} {}

        Vector(const Vector&) = delete;
        Vector& operator=(const Vector&) = delete;

        Vector(Vector&& other) noexcept
            : m_raw(other.m_raw) {
            other.release_storage();
        }

        Vector& operator=(Vector&& other) noexcept {
            Vector taken(std::move(other));
            std::swap(m_raw, taken.m_raw);
            return *this;
        }

        ~Vector() { reset(); }

        /// @brief Returns a copy of the vector that uses the same allocator.
        ///
        /// Each element is copied with its copy constructor or, if it has none, with its own `copy()`.
        [[nodiscard]] Vector copy() const
            requires CopyableElement<T>
        {
            return copy(allocator());
        }

        /// @brief Returns a copy of the vector that uses `allocator`.
        ///
        /// Each element is copied with its copy constructor or, if it has none, with its own `copy()`.
        /// `allocator` is not passed to the elements, so elements that are containers keep their own allocators in the copy.
        ///
        /// @param allocator Allocates the memory of the copy. If null, the default allocator is used.
        /// @pre `allocator` outlives the copy, even if the elements are moved to another vector.
        [[nodiscard]] Vector copy(memory::Allocator* allocator) const
            requires CopyableElement<T>
        {
            Vector result(allocator);
            result.reserve(size());
            result.append(this->span());
            return result;
        }

        [[nodiscard]] T* data() noexcept { return static_cast<T*>(m_raw.data); }

        [[nodiscard]] const T* data() const noexcept { return static_cast<const T*>(m_raw.data); }

        [[nodiscard]] std::uint32_t size() const noexcept { return m_raw.count; }

        [[nodiscard]] std::uint32_t capacity() const noexcept { return m_raw.capacity; }

        /// @brief Returns the allocator of the vector, or `nullptr` for the default allocator.
        [[nodiscard]] memory::Allocator* allocator() const noexcept { return memory::Allocator::from_c(m_raw.allocator); }

        /// @brief Makes room for at least `capacity` elements in total.
        ///
        /// Does nothing if the vector already has that capacity. Otherwise, the new capacity is exactly `capacity`, with no extra room.
        /// Calling it before every insertion therefore causes more reallocations than letting the vector grow by itself.
        ///
        /// @note Invalidates: pointers and references to all elements, if the capacity changes.
        void reserve(std::uint32_t capacity) {
            check_element();
            if (capacity > m_raw.capacity)
                detail::reserve_buffer(m_raw, capacity, detail::ELEMENT_LAYOUT<T>);
        }

        /// @brief Makes room for at least `capacity` elements like `reserve()`, but returns `false` on failure instead of calling `fail()`.
        ///
        /// @return `false` if the allocation fails. The vector is then unchanged.
        /// @note Invalidates: pointers and references to all elements, if the capacity changes.
        [[nodiscard]] bool try_reserve(std::uint32_t capacity) noexcept {
            check_element();
            return capacity <= m_raw.capacity || detail::try_reserve_buffer(m_raw, capacity, detail::ELEMENT_LAYOUT<T>);
        }

        /// @brief Reduces the capacity to the number of elements, or frees the block if the vector is empty.
        ///
        /// If the allocator cannot provide the smaller block, the capacity does not change.
        ///
        /// @note Invalidates: pointers and references to all elements, if the capacity changes.
        void shrink_to_fit() {
            check_element();
            detail::shrink_buffer(m_raw, detail::ELEMENT_LAYOUT<T>);
        }

        /// @brief Destroys all elements and frees the memory.
        ///
        /// Unlike `clear()`, does not keep the capacity. The vector keeps its allocator and can be used again.
        void reset() noexcept {
            this->clear();
            if (m_raw.data != nullptr)
                detail::free_buffer(m_raw, detail::ELEMENT_LAYOUT<T>);
        }

        /// @brief Returns this vector as a `brasa_vector_t`, to pass to C code.
        ///
        /// C functions that receive it must also receive the operations returned by `element_ops<T>()`.
        ///
        /// @return A reference to this vector, not a copy, valid for as long as the vector is.
        [[nodiscard]] brasa_vector_t& raw() noexcept { return m_raw; }

        /// @brief Returns this vector as a read-only `brasa_vector_t`, to pass to C code.
        ///
        /// @return A reference to this vector, not a copy, valid for as long as the vector is.
        [[nodiscard]] const brasa_vector_t& raw() const noexcept { return m_raw; }

        /// @brief Converts a `brasa_vector_t` to a `Vector` without copying it.
        ///
        /// The destructor of `Vector` does not run for `raw`.
        /// To free the memory, call `reset()` on the result or move it to another `Vector`.
        ///
        /// @return A reference to `raw` itself, valid for as long as `raw` is.
        /// @pre The elements of `raw` are of type `T`. A zeroed `raw` is an empty vector of any type.
        [[nodiscard]] static Vector& from_raw(brasa_vector_t& raw) noexcept {
            static_assert(std::is_standard_layout_v<Vector> && sizeof(Vector) == sizeof(brasa_vector_t));
            // SAFETY: `Vector` is standard-layout and `m_raw` is its only member, so both types have the same address and layout.
            return reinterpret_cast<Vector&>(raw);
        }

    private:
        friend detail::VectorBase<Vector, T>;

        // `T` can be incomplete when the class is instantiated, as in a struct that contains a vector of itself.
        // The functions that need the complete type call this check instead.
        static constexpr void check_element() noexcept {
            static_assert(is_trivially_relocatable_v<T>, "the elements of a vector must be trivially relocatable");
        }

        void set_size(std::uint32_t count) noexcept { m_raw.count = count; }

        void grow(std::uint64_t required) noexcept {
            check_element();
            detail::grow_buffer(m_raw, required, m_raw.capacity, detail::ELEMENT_LAYOUT<T>);
        }

        [[nodiscard]] bool try_grow(std::uint64_t required) noexcept {
            check_element();
            return detail::try_grow_buffer(m_raw, required, m_raw.capacity, detail::ELEMENT_LAYOUT<T>);
        }

        static void vacate(T*, std::uint32_t) noexcept {}

        void release_storage() noexcept {
            m_raw.data = nullptr;
            m_raw.count = 0;
            m_raw.capacity = 0;
        }

        brasa_vector_t m_raw = {};
    };

    template<typename T>
    struct is_trivially_relocatable<Vector<T>> : std::true_type {};

    template<typename T>
    struct is_zero_constructible<Vector<T>> : std::true_type {};
}
