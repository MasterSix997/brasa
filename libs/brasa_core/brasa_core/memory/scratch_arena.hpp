#pragma once

#include <brasa_core/export.h>
#include <brasa_core/memory/allocator.hpp>

#include <cstddef>

namespace brasa::memory {
    namespace detail {
        class ScratchArenaBase : public AllocatorImpl<ScratchArenaBase> {
        public:
            /// @brief Frees every block at once, so the arena can be reused.
            ///
            /// Returns all chunks to the parent and starts again from the inline buffer, if there is one. Does not run destructors.
            ///
            /// @pre No container, nested arena or other object is still using memory from this arena.
            /// @note Invalidates: every block allocated from the arena.
            /// @note Cost: one parent deallocation per chunk.
            BRASA_CORE_API void reset() noexcept;

        protected:
            /// @param buffer Inline buffer of the derived class, or null if it has none.
            /// @param size Size of `buffer`, in bytes. Zero if `buffer` is null.
            /// @param parent Provides the chunks. If null, the default allocator is used.
            ScratchArenaBase(std::byte* buffer, std::size_t size, Allocator* parent) noexcept
                : m_parent(parent)
                , m_buffer(buffer)
                , m_buffer_size(size)
                , m_cursor(buffer)
                , m_end(buffer + size) {}

            ~ScratchArenaBase() { reset(); }

        private:
            friend AllocatorImpl<ScratchArenaBase>;

            struct Chunk;

            BRASA_CORE_API void* do_allocate(std::size_t size, std::size_t alignment) noexcept;
            BRASA_CORE_API void* do_reallocate(void* pointer, std::size_t old_size, std::size_t new_size, std::size_t alignment) noexcept;
            BRASA_CORE_API void do_deallocate(void* pointer, std::size_t size, std::size_t alignment) noexcept;

            void* take(std::size_t size, std::size_t alignment) noexcept;
            bool add_chunk(std::size_t size, std::size_t alignment) noexcept;

            Allocator* m_parent;
            std::byte* m_buffer;
            std::size_t m_buffer_size;
            std::byte* m_cursor;
            std::byte* m_end;
            std::byte* m_last = nullptr;
            Chunk* m_chunks = nullptr;
        };
    }

    /// @brief Allocates temporary memory from an inline buffer and frees it all at once.
    ///
    /// The inline buffer is part of the arena object, so a local arena keeps it on the stack.
    /// When the buffer is full, the arena requests chunks of increasing size from the parent.
    /// `reset()` and the destructor return the chunks to the parent, without running the destructors of objects in the arena.
    ///
    /// Freeing a block makes its space available again only if it was the last one allocated.
    /// This works for one block at a time: the block allocated before it does not become the last one.
    ///
    /// The last block also grows in place while it fits in the current buffer or chunk.
    /// In any other case, growing copies the block, and the original space stays in use until `reset()`. Shrinking never moves a block.
    ///
    /// To nest arenas, pass the outer arena as the parent of the inner one.
    ///
    /// @pre The parent outlives the arena. Reset or destroy an inner arena before resetting the outer one.
    /// @note Thread safety: not thread-safe.
    template<std::size_t InlineBytes>
    class ScratchArena final : public detail::ScratchArenaBase {
    public:
        /// @param parent Provides the chunks. If null, the default allocator is used.
        explicit ScratchArena(Allocator* parent = nullptr) noexcept
            : ScratchArenaBase(m_storage, STORAGE_SIZE, parent) {}

    private:
        // The object is padded to this size anyway because of `alignas`, so the arena uses that space too.
        static constexpr std::size_t STORAGE_SIZE = (InlineBytes + alignof(std::max_align_t) - 1)
            / alignof(std::max_align_t)
            * alignof(std::max_align_t);

        alignas(std::max_align_t) std::byte m_storage[STORAGE_SIZE];
    };

    /// @brief Allocates temporary memory from chunks of a parent allocator and frees it all at once.
    ///
    /// Works like the other arenas, but has no inline buffer: the first allocation already requests a chunk from the parent.
    /// The constructor does not allocate.
    ///
    /// @pre The parent outlives the arena. Reset or destroy an inner arena before resetting the outer one.
    /// @note Thread safety: not thread-safe.
    template<>
    class ScratchArena<0> final : public detail::ScratchArenaBase {
    public:
        /// @param parent Provides the chunks. If null, the default allocator is used.
        explicit ScratchArena(Allocator* parent = nullptr) noexcept
            : ScratchArenaBase(nullptr, 0, parent) {}
    };
}
