#pragma once

/**
 * @file create.hpp
 * @brief Creates objects and allocates arrays through an `Allocator`.
 *
 * Memory must be freed with the allocator that returned it, and that allocator must stay valid until then.
 */
#include <brasa_core/failure.hpp>
#include <brasa_core/memory/allocator.hpp>

#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>

namespace brasa::memory {
    namespace detail {
        /// Frees the block if the constructor of the object throws. Call `dismiss()` after the construction to keep the block.
        class BlockGuard {
        public:
            BlockGuard(Allocator& allocator, void* block, std::size_t size, std::size_t alignment) noexcept
                : m_allocator(&allocator)
                , m_block(block)
                , m_size(size)
                , m_alignment(alignment) {}

            BlockGuard(const BlockGuard&) = delete;
            BlockGuard& operator=(const BlockGuard&) = delete;

            ~BlockGuard() { m_allocator->deallocate(m_block, m_size, m_alignment); }

            void dismiss() noexcept { m_block = nullptr; }

        private:
            Allocator* m_allocator;
            void* m_block;
            std::size_t m_size;
            std::size_t m_alignment;
        };
    }

    /// @brief Allocates uninitialized memory for `count` elements, without constructing them.
    ///
    /// If the allocation fails or the size in bytes overflows, reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
    ///
    /// @param allocator Allocates the memory. If null, the default allocator is used.
    /// @param count Number of elements, not bytes.
    /// @return The array, to be freed with `deallocate_array()`, or `nullptr` if `count` is zero.
    template<typename T>
    [[nodiscard]] T* allocate_array(Allocator* allocator, std::uint32_t count) noexcept {
        const std::size_t length = count;
        if (length > SIZE_MAX / sizeof(T))
            fail({.kind = FailureKind::OutOfMemory, .message = "array too large", .size = SIZE_MAX, .alignment = alignof(T)});

        return static_cast<T*>(allocator_or_default(allocator).allocate(length * sizeof(T), alignof(T)));
    }

    /// @brief Frees an array without destroying its elements.
    ///
    /// @param allocator Frees the memory. If null, the default allocator is used.
    /// @param pointer The array to free. If null, the call does nothing.
    /// @param count Number of elements in the array, not bytes.
    /// @pre `pointer` is null or came from `allocate_array<T>()` with the same `allocator` and `count`.
    template<typename T>
    void deallocate_array(Allocator* allocator, T* pointer, std::uint32_t count) noexcept {
        allocator_or_default(allocator).deallocate(const_cast<std::remove_cv_t<T>*>(pointer), std::size_t{count} * sizeof(T), alignof(T));
    }

    /// @brief Allocates memory for a `T` and constructs the object.
    ///
    /// If the allocation fails, reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
    /// If the constructor throws, frees the memory and lets the exception propagate.
    ///
    /// @param allocator Allocates the memory. If null, the default allocator is used.
    /// @param args Arguments forwarded to the constructor of `T`.
    /// @return The object, to be destroyed with `destroy()` and the same allocator.
    template<typename T, typename... Args>
        requires std::is_constructible_v<T, Args&&...>
    [[nodiscard]] T* create(Allocator* allocator, Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args&&...>) {
        Allocator& target = allocator_or_default(allocator);
        void* const block = target.allocate(sizeof(T), alignof(T));
        // SAFETY: `block` is uninitialized and has the size and alignment of `T`.
        if constexpr (std::is_nothrow_constructible_v<T, Args&&...>) {
            return ::new (block) T(std::forward<Args>(args)...);
        } else {
            detail::BlockGuard guard(target, block, sizeof(T), alignof(T));
            T* const object = ::new (block) T(std::forward<Args>(args)...);
            guard.dismiss();
            return object;
        }
    }

    /// @brief Destroys an object and frees its memory.
    ///
    /// @param allocator Frees the memory. If null, the default allocator is used.
    /// @param object The object to destroy. If null, the call does nothing.
    /// @pre `object` is null or came from `create<T>()` with the same `allocator`.
    /// Do not pass a pointer to a base class, because the memory is freed with the size and alignment of `T`.
    template<typename T>
    void destroy(Allocator* allocator, T* object) noexcept {
        if (object == nullptr)
            return;

        object->~T();
        allocator_or_default(allocator).deallocate(const_cast<std::remove_cv_t<T>*>(object), sizeof(T), alignof(T));
    }
}
