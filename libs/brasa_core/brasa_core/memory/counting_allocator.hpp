#pragma once

#include <brasa_core/export.h>
#include <brasa_core/memory/allocator.hpp>

#include <cstddef>

namespace brasa::memory {
    /// @brief Forwards every call to a parent allocator and counts the allocated blocks and bytes.
    ///
    /// Calls made directly to the parent are not counted, and neither are failed allocations.
    /// The destructor does not free the blocks that are still allocated.
    ///
    /// @pre The parent outlives this allocator. Blocks allocated here are also resized and freed here, not through the parent.
    /// @note Thread safety: not thread-safe, even if the parent is. Reading the counts also requires synchronization.
    class CountingAllocator final : public AllocatorImpl<CountingAllocator> {
    public:
        /// @param parent Allocates and frees the memory. If null, the default allocator is used.
        explicit CountingAllocator(Allocator* parent = nullptr) noexcept
            : m_parent(parent) {}

        /// @brief Returns the number of blocks allocated since construction or the last `reset_counts()`.
        ///
        /// Resizing an existing block does not count as an allocation, even if the block moves.
        [[nodiscard]] std::size_t allocation_count() const noexcept { return m_allocation_count; }

        [[nodiscard]] std::size_t live_allocations() const noexcept { return m_live_allocations; }

        /// @brief Returns the total size of the blocks still allocated, as requested by the callers.
        ///
        /// Memory that the parent adds for alignment or bookkeeping is not included.
        [[nodiscard]] std::size_t live_bytes() const noexcept { return m_live_bytes; }

        /// @brief Sets `allocation_count()` to zero, without changing `live_allocations()` or `live_bytes()`.
        void reset_counts() noexcept { m_allocation_count = 0; }

    private:
        friend AllocatorImpl<CountingAllocator>;

        BRASA_CORE_API void* do_allocate(std::size_t size, std::size_t alignment) noexcept;
        BRASA_CORE_API void* do_reallocate(void* pointer, std::size_t old_size, std::size_t new_size, std::size_t alignment) noexcept;
        BRASA_CORE_API void do_deallocate(void* pointer, std::size_t size, std::size_t alignment) noexcept;

        Allocator* m_parent;
        std::size_t m_allocation_count = 0;
        std::size_t m_live_allocations = 0;
        std::size_t m_live_bytes = 0;
    };
}
