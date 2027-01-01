#pragma once

#include <brasa_core/c/allocator.h>
#include <brasa_core/export.h>

#include <cstddef>

namespace brasa::memory {
    /// @brief Allocates, resizes and frees raw memory.
    ///
    /// An allocator works on bytes and never constructs or destroys objects. `create()` and `destroy()` do that on top of it.
    /// Every block belongs to the caller, who must resize and free it with the same allocator and alignment used to allocate it.
    /// Alignments are in bytes and must be a power of two, even when the size is zero.
    ///
    /// Functions and types that take an `Allocator*` use `default_allocator()` when the pointer is null.
    ///
    /// To implement an allocator in C++, derive from `AllocatorImpl`. To use one written in C, convert it with `from_c()`.
    ///
    /// @pre The allocator outlives its blocks and every object that keeps a pointer to it.
    /// @note Thread safety: depends on the implementation.
    class Allocator {
    public:
        Allocator(const Allocator&) = delete;
        Allocator& operator=(const Allocator&) = delete;

        /// @brief Allocates `size` uninitialized bytes.
        ///
        /// If the allocation fails, reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
        ///
        /// @return The block, or `nullptr` if `size` is zero.
        [[nodiscard]] BRASA_CORE_API void* allocate(std::size_t size, std::size_t alignment) noexcept;

        /// @brief Allocates `size` uninitialized bytes like `allocate()`, but returns `nullptr` on failure instead of calling `fail()`.
        ///
        /// @return The block, or `nullptr` if `size` is zero or the allocation fails.
        [[nodiscard]] BRASA_CORE_API void* try_allocate(std::size_t size, std::size_t alignment) noexcept;

        /// @brief Resizes a block, keeping its first `min(old_size, new_size)` bytes.
        ///
        /// The block may move. If the allocation fails, reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
        ///
        /// @param pointer The block to resize. If null, a new block is allocated.
        /// @param old_size Current size of the block, in bytes. Ignored if `pointer` is null.
        /// @param new_size New size of the block, in bytes. If zero, the block is freed without running destructors.
        /// @param alignment Alignment of the block. Resizing cannot change it.
        /// @return The resized block, or `nullptr` if `new_size` is zero.
        /// @pre `pointer` is null or a block from this allocator.
        /// Objects in the block are trivially relocatable, because only their bytes are copied when the block moves.
        /// @note Invalidates: every pointer into the original block, even if the block does not move.
        [[nodiscard]] BRASA_CORE_API void* reallocate(
            void* pointer,
            std::size_t old_size,
            std::size_t new_size,
            std::size_t alignment
        ) noexcept;

        /// @brief Resizes a block like `reallocate()`, but returns `nullptr` on failure instead of calling `fail()`.
        ///
        /// On failure, the original block stays valid and unchanged, and still belongs to the caller.
        /// On success, the first `min(old_size, new_size)` bytes are kept and the block may move.
        ///
        /// @param pointer The block to resize. If null, a new block is allocated.
        /// @param old_size Current size of the block, in bytes. Ignored if `pointer` is null.
        /// @param new_size New size of the block, in bytes. If zero, the block is freed without running destructors.
        /// @param alignment Alignment of the block. Resizing cannot change it.
        /// @return The resized block, or `nullptr` if `new_size` is zero or the allocation fails.
        /// @pre `pointer` is null or a block from this allocator.
        /// Objects in the block are trivially relocatable, because only their bytes are copied when the block moves.
        /// @note Invalidates: on success, every pointer into the original block, even if the block does not move.
        [[nodiscard]] BRASA_CORE_API void* try_reallocate(
            void* pointer,
            std::size_t old_size,
            std::size_t new_size,
            std::size_t alignment
        ) noexcept;

        /// @brief Frees a block without running destructors.
        ///
        /// @param pointer The block to free. If null, the call does nothing.
        /// @param size Current size of the block, in bytes.
        /// @param alignment Alignment used to allocate the block.
        /// @pre `pointer` is null or a block from this allocator.
        /// @note Invalidates: every pointer into the block.
        BRASA_CORE_API void deallocate(void* pointer, std::size_t size, std::size_t alignment) noexcept;

        /// @brief Returns this allocator as a `brasa_allocator_t`, to pass to C code.
        ///
        /// C code uses it through `brasa_allocate()`, `brasa_reallocate()` and `brasa_deallocate()`.
        ///
        /// @return A pointer to this allocator, valid for as long as the allocator is.
        [[nodiscard]] brasa_allocator_t* c() noexcept { return &m_functions; }

        /// @brief Converts a C allocator to an `Allocator` without copying it.
        ///
        /// @return A pointer to `allocator` itself, valid for as long as `allocator` is, or `nullptr` if `allocator` is null.
        [[nodiscard]] static Allocator* from_c(brasa_allocator_t* allocator) noexcept {
            // SAFETY: `Allocator` is standard-layout and `m_functions` is its only member, so both types have the same address and layout.
            return reinterpret_cast<Allocator*>(allocator);
        }

    protected:
        constexpr explicit Allocator(const brasa_allocator_t& functions) noexcept
            : m_functions(functions) {}

        ~Allocator() = default;

    private:
        brasa_allocator_t m_functions;
    };

    /// @brief Implements `Allocator` by calling three member functions of `Derived`.
    ///
    /// Derive as `class MyAllocator : public AllocatorImpl<MyAllocator>` and define:
    /// - `do_allocate(size, alignment)`, which returns an uninitialized block, or `nullptr` on failure.
    /// - `do_reallocate(pointer, old_size, new_size, alignment)`, which returns the resized block, or `nullptr` on failure.
    /// - `do_deallocate(pointer, size, alignment)`, which frees the block.
    ///
    /// `do_reallocate()` can move the block, but must keep its first `min(old_size, new_size)` bytes.
    /// On failure, it must leave the original block unchanged.
    ///
    /// If these functions are private, declare `AllocatorImpl<MyAllocator>` as a friend.
    ///
    /// `Allocator` handles zero sizes and null blocks, so these functions never receive them.
    /// It also reports allocation failures, so they only have to return `nullptr`.
    ///
    /// @warning These functions must not throw. If one does, `std::terminate()` is called.
    template<typename Derived>
    class AllocatorImpl : public Allocator {
    protected:
        constexpr AllocatorImpl() noexcept
            : Allocator(
                  {
                      .context = this,
                      .allocate = &call_allocate,
                      .reallocate = &call_reallocate,
                      .deallocate = &call_deallocate,
                  }
              ) {}

        ~AllocatorImpl() = default;

    private:
        // SAFETY: the constructor stores `this` in `context`, and `Derived` is the class that inherits from this base.
        static Derived& self(void* context) noexcept { return static_cast<Derived&>(*static_cast<AllocatorImpl*>(context)); }

        static void* call_allocate(void* context, std::size_t size, std::size_t alignment) noexcept {
            return self(context).do_allocate(size, alignment);
        }

        static void* call_reallocate(
            void* context,
            void* pointer,
            std::size_t old_size,
            std::size_t new_size,
            std::size_t alignment
        ) noexcept {
            return self(context).do_reallocate(pointer, old_size, new_size, alignment);
        }

        static void call_deallocate(void* context, void* pointer, std::size_t size, std::size_t alignment) noexcept {
            self(context).do_deallocate(pointer, size, alignment);
        }
    };

    /// @brief Returns the default allocator, which uses the system heap.
    ///
    /// @return A reference to an allocator owned by the library and valid for as long as the library is loaded.
    /// @note Thread safety: can be used from several threads at the same time.
    [[nodiscard]] BRASA_CORE_API Allocator& default_allocator() noexcept;

    [[nodiscard]] inline Allocator& allocator_or_default(Allocator* allocator) noexcept {
        return allocator != nullptr ? *allocator : default_allocator();
    }
}
