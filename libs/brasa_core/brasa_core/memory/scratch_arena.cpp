#include <brasa_core/memory/scratch_arena.hpp>

#include <brasa_core/memory/allocator.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new> // IWYU pragma: keep

namespace brasa::memory::detail {
    struct alignas(std::max_align_t) ScratchArenaBase::Chunk {
        Chunk* previous;
        std::size_t size;
    };

    namespace {
        constexpr std::size_t MIN_CHUNK_SIZE = 1024;
    }

    void ScratchArenaBase::reset() noexcept {
        // The newest chunk is freed first. If the parent is an arena and the chunk is its last block, the parent can use that space again.
        while (m_chunks != nullptr) {
            Chunk* const previous = m_chunks->previous;
            allocator_or_default(m_parent).deallocate(m_chunks, m_chunks->size, alignof(Chunk));
            m_chunks = previous;
        }

        m_cursor = m_buffer;
        m_end = m_buffer + m_buffer_size;
        m_last = nullptr;
    }

    void* ScratchArenaBase::do_allocate(std::size_t size, std::size_t alignment) noexcept {
        if (void* block = take(size, alignment))
            return block;

        return add_chunk(size, alignment) ? take(size, alignment) : nullptr;
    }

    void* ScratchArenaBase::do_reallocate(void* pointer, std::size_t old_size, std::size_t new_size, std::size_t alignment) noexcept {
        auto* const block = static_cast<std::byte*>(pointer);
        // SAFETY: `m_last` is in the same buffer or chunk as `m_end`, so the subtraction is valid if `block` is equal to it.
        if (block == m_last && new_size <= static_cast<std::size_t>(m_end - block)) {
            m_cursor = block + new_size;
            return block;
        }

        if (new_size <= old_size)
            return block;

        void* const moved = do_allocate(new_size, alignment);
        if (moved != nullptr)
            // SAFETY: the new block is larger than `old_size` and does not overlap the old one, which stays in the arena.
            std::memcpy(moved, block, old_size);

        return moved;
    }

    void ScratchArenaBase::do_deallocate(void* pointer, std::size_t, std::size_t) noexcept {
        if (pointer != m_last)
            return;

        m_cursor = m_last;
        m_last = nullptr;
    }

    void* ScratchArenaBase::take(std::size_t size, std::size_t alignment) noexcept {
        const std::size_t padding = (alignment - reinterpret_cast<std::uintptr_t>(m_cursor) % alignment) % alignment;
        // SAFETY: both pointers are in the same buffer or chunk, or both are null if there is none yet.
        const auto available = static_cast<std::size_t>(m_end - m_cursor);
        if (padding > available || size > available - padding)
            return nullptr;

        m_last = m_cursor + padding;
        m_cursor = m_last + size;
        return m_last;
    }

    bool ScratchArenaBase::add_chunk(std::size_t size, std::size_t alignment) noexcept {
        const std::size_t overhead = sizeof(Chunk) + (alignment - 1);
        if (size > SIZE_MAX - overhead)
            return false;

        const std::size_t previous_size = m_chunks != nullptr ? m_chunks->size : m_buffer_size;
        const std::size_t grown = previous_size > SIZE_MAX / 2 ? previous_size : previous_size * 2;
        std::size_t chunk_size = grown > MIN_CHUNK_SIZE ? grown : MIN_CHUNK_SIZE;
        if (chunk_size < size + overhead)
            chunk_size = size + overhead;

        Allocator& parent = allocator_or_default(m_parent);
        void* block = parent.try_allocate(chunk_size, alignof(Chunk));
        if (block == nullptr && chunk_size > size + overhead) {
            // The parent can still have room for a chunk that holds only this block.
            chunk_size = size + overhead;
            block = parent.try_allocate(chunk_size, alignof(Chunk));
        }

        if (block == nullptr)
            return false;

        // SAFETY: `block` is aligned for `Chunk` and has room for it before the bytes that the arena uses.
        m_chunks = ::new (block) Chunk{.previous = m_chunks, .size = chunk_size};
        m_cursor = static_cast<std::byte*>(block) + sizeof(Chunk);
        m_end = static_cast<std::byte*>(block) + chunk_size;
        return true;
    }
}
