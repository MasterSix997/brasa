#include <brasa_core/memory/counting_allocator.hpp>

#include <brasa_core/memory/allocator.hpp>

#include <cstddef>

namespace brasa::memory {
    void* CountingAllocator::do_allocate(std::size_t size, std::size_t alignment) noexcept {
        void* block = allocator_or_default(m_parent).try_allocate(size, alignment);
        if (block != nullptr) {
            ++m_allocation_count;
            ++m_live_allocations;
            m_live_bytes += size;
        }

        return block;
    }

    void* CountingAllocator::do_reallocate(void* pointer, std::size_t old_size, std::size_t new_size, std::size_t alignment) noexcept {
        void* block = allocator_or_default(m_parent).try_reallocate(pointer, old_size, new_size, alignment);
        if (block != nullptr)
            m_live_bytes = m_live_bytes - old_size + new_size;

        return block;
    }

    void CountingAllocator::do_deallocate(void* pointer, std::size_t size, std::size_t alignment) noexcept {
        allocator_or_default(m_parent).deallocate(pointer, size, alignment);
        --m_live_allocations;
        m_live_bytes -= size;
    }
}
