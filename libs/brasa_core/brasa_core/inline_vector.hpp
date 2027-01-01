#pragma once

#include <brasa_core/c/vector.h>
#include <brasa_core/container/detail/vector_base.hpp>
#include <brasa_core/container/detail/vector_buffer.hpp>
#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/memory/detail/bytes.hpp>
#include <brasa_core/type/relocatable.hpp>

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace brasa {
    /// @brief Holds a sequence of elements, storing up to `N` of them inside the object and more than that in a heap block.
    ///
    /// Has the functions of `Vector`, except `raw()` and `from_raw()`. No memory is allocated while the capacity is at most `N`.
    /// When the vector needs more room, all elements move to a block from its allocator.
    ///
    /// The elements then stay in the block, even if some are removed and the others would fit inside the object.
    /// To return to the inline storage, call `shrink_to_fit()` with at most `N` elements, or `reset()`.
    ///
    /// A default-constructed `InlineVector` is empty and uses the default allocator, and so does one whose bytes are all zero.
    ///
    /// Copies are explicit, through `copy()`. Moving an `InlineVector` leaves the source empty, with the same allocator.
    /// Unlike in `Vector`, moving can invalidate pointers to the elements, because inline elements move together with the object.
    ///
    /// The vector moves its elements by copying their bytes, without running move constructors or destructors.
    /// `T` must therefore be trivially relocatable, as declared by `is_trivially_relocatable`.
    ///
    /// If an allocation fails, the vector reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
    /// `try_push_back()` and `try_reserve()` return `false` instead.
    ///
    /// If a constructor of `T` throws while elements are added, the vector keeps the elements it had and the exception propagates.
    /// The capacity can still increase.
    template<typename T, std::uint32_t N>
    class InlineVector : public detail::VectorBase<InlineVector<T, N>, T> {
        static_assert(N > 0, "use Vector for a vector without inline elements");
        static_assert(is_trivially_relocatable_v<T>, "the elements of a vector must be trivially relocatable");

    public:
        InlineVector() noexcept = default;

        /// @brief Creates an empty vector that uses `allocator`.
        ///
        /// Does not allocate memory.
        ///
        /// @param allocator Allocates the memory of the elements. If null, the default allocator is used.
        /// @pre `allocator` outlives the vector, even if the elements are moved to another vector.
        explicit InlineVector(memory::Allocator* allocator) noexcept
            : m_allocator(allocator) {}

        InlineVector(const InlineVector&) = delete;
        InlineVector& operator=(const InlineVector&) = delete;

        InlineVector(InlineVector&& other) noexcept
            : m_allocator(other.m_allocator) {
            take_elements(other);
        }

        InlineVector& operator=(InlineVector&& other) noexcept {
            if (this != &other) {
                reset();
                m_allocator = other.m_allocator;
                take_elements(other);
            }

            return *this;
        }

        ~InlineVector() { reset(); }

        /// @brief Returns a copy of the vector that uses the same allocator.
        ///
        /// Each element is copied with its copy constructor or, if it has none, with its own `copy()`.
        /// The copy stores its elements inline if they fit, even if this vector uses a heap block.
        [[nodiscard]] InlineVector copy() const
            requires CopyableElement<T>
        {
            return copy(m_allocator);
        }

        /// @brief Returns a copy of the vector that uses `allocator`.
        ///
        /// Each element is copied with its copy constructor or, if it has none, with its own `copy()`.
        /// `allocator` is not passed to the elements, so elements that are containers keep their own allocators in the copy.
        /// The copy stores its elements inline if they fit, even if this vector uses a heap block.
        ///
        /// @param allocator Allocates the memory of the copy. If null, the default allocator is used.
        /// @pre `allocator` outlives the copy, even if the elements are moved to another vector.
        [[nodiscard]] InlineVector copy(memory::Allocator* allocator) const
            requires CopyableElement<T>
        {
            InlineVector result(allocator);
            result.reserve(m_count);
            result.append(this->span());
            return result;
        }

        [[nodiscard]] T* data() noexcept {
            // SAFETY: the elements live in `m_storage` itself while there is no heap block.
            return is_inline() ? reinterpret_cast<T*>(m_storage.elements) : m_storage.heap;
        }

        [[nodiscard]] const T* data() const noexcept {
            // SAFETY: the elements live in `m_storage` itself while there is no heap block.
            return is_inline() ? reinterpret_cast<const T*>(m_storage.elements) : m_storage.heap;
        }

        [[nodiscard]] std::uint32_t size() const noexcept { return m_count; }

        [[nodiscard]] std::uint32_t capacity() const noexcept { return is_inline() ? N : m_heap_capacity; }

        /// @brief Returns whether the elements are stored inside the object, without a heap block.
        [[nodiscard]] bool is_inline() const noexcept { return m_heap_capacity == 0; }

        /// @brief Returns the allocator of the vector, or `nullptr` for the default allocator.
        [[nodiscard]] memory::Allocator* allocator() const noexcept { return m_allocator; }

        /// @brief Makes room for at least `capacity` elements in total.
        ///
        /// Does nothing if the vector already has that capacity. Otherwise, the new capacity is exactly `capacity`, with no extra room.
        /// Calling it before every insertion therefore causes more reallocations than letting the vector grow by itself.
        ///
        /// @note Invalidates: pointers and references to all elements, if the capacity changes.
        void reserve(std::uint32_t capacity) {
            if (capacity <= this->capacity())
                return;

            brasa_vector_t block = heap_block();
            detail::reserve_buffer(block, capacity, detail::ELEMENT_LAYOUT<T>);
            use_block(block);
        }

        /// @brief Makes room for at least `capacity` elements like `reserve()`, but returns `false` on failure instead of calling `fail()`.
        ///
        /// @return `false` if the allocation fails. The vector is then unchanged.
        /// @note Invalidates: pointers and references to all elements, if the capacity changes.
        [[nodiscard]] bool try_reserve(std::uint32_t capacity) noexcept {
            if (capacity <= this->capacity())
                return true;

            brasa_vector_t block = heap_block();
            if (!detail::try_reserve_buffer(block, capacity, detail::ELEMENT_LAYOUT<T>))
                return false;

            use_block(block);
            return true;
        }

        /// @brief Moves the elements back to the inline storage if they fit, or reduces the heap block to the number of elements.
        ///
        /// If the allocator cannot provide the smaller block, the capacity does not change.
        ///
        /// @note Invalidates: pointers and references to all elements, if the capacity changes.
        void shrink_to_fit() {
            if (is_inline())
                return;

            brasa_vector_t block = heap_block();
            if (m_count > N) {
                detail::shrink_buffer(block, detail::ELEMENT_LAYOUT<T>);
                use_block(block);
                return;
            }

            // SAFETY: the elements are trivially relocatable and fit in the inline storage, which the heap pointer no longer needs.
            detail::copy_bytes(m_storage.elements, block.data, std::size_t{m_count} * sizeof(T));
            m_heap_capacity = 0;
            detail::free_buffer(block, detail::ELEMENT_LAYOUT<T>);
        }

        /// @brief Destroys all elements, frees the heap block and returns to the inline storage.
        ///
        /// Unlike `clear()`, does not keep the capacity. The vector keeps its allocator and can be used again.
        void reset() noexcept {
            this->clear();
            if (is_inline())
                return;

            brasa_vector_t block = heap_block();
            m_heap_capacity = 0;
            detail::free_buffer(block, detail::ELEMENT_LAYOUT<T>);
        }

    private:
        friend detail::VectorBase<InlineVector, T>;

        // Describes the heap block as a `brasa_vector_t`, for the buffer functions shared with `Vector`.
        // While the elements are inline there is no block, so `data` is null and `capacity` is zero.
        [[nodiscard]] brasa_vector_t heap_block() const noexcept {
            return {
                .data = is_inline() ? nullptr : m_storage.heap,
                .count = m_count,
                .capacity = m_heap_capacity,
                .allocator = m_allocator != nullptr ? m_allocator->c() : nullptr,
            };
        }

        // Starts using `block`, first moving the elements into it if they are still inline.
        void use_block(const brasa_vector_t& block) noexcept {
            // SAFETY: the elements are trivially relocatable, and a new block has room for all of them.
            if (is_inline())
                detail::copy_bytes(block.data, m_storage.elements, std::size_t{m_count} * sizeof(T));

            m_storage.heap = static_cast<T*>(block.data);
            m_heap_capacity = block.capacity;
        }

        void set_size(std::uint32_t count) noexcept { m_count = count; }

        void grow(std::uint64_t required) noexcept {
            brasa_vector_t block = heap_block();
            detail::grow_buffer(block, required, capacity(), detail::ELEMENT_LAYOUT<T>);
            use_block(block);
        }

        [[nodiscard]] bool try_grow(std::uint64_t required) noexcept {
            brasa_vector_t block = heap_block();
            if (!detail::try_grow_buffer(block, required, capacity(), detail::ELEMENT_LAYOUT<T>))
                return false;

            use_block(block);
            return true;
        }

        static void vacate(T*, std::uint32_t) noexcept {}

        void take_elements(InlineVector& other) noexcept {
            // SAFETY: the elements are trivially relocatable, and `other` forgets them.
            if (other.is_inline())
                detail::copy_bytes(m_storage.elements, other.m_storage.elements, std::size_t{other.m_count} * sizeof(T));
            else
                m_storage.heap = other.m_storage.heap;

            m_count = std::exchange(other.m_count, 0);
            m_heap_capacity = std::exchange(other.m_heap_capacity, 0);
        }

        union Storage {
            T* heap;
            alignas(T) std::byte elements[std::size_t{N} * sizeof(T)];
        };

        Storage m_storage = {nullptr};
        std::uint32_t m_count = 0;
        // Zero while the elements are inline.
        std::uint32_t m_heap_capacity = 0;
        memory::Allocator* m_allocator = nullptr;
    };

    template<typename T, std::uint32_t N>
    struct is_trivially_relocatable<InlineVector<T, N>> : std::true_type {};

    template<typename T, std::uint32_t N>
    struct is_zero_constructible<InlineVector<T, N>> : std::true_type {};
}
