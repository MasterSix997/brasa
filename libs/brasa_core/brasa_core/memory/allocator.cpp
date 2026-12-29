#include <brasa_core/memory/allocator.hpp>

#include <brasa_core/c/allocator.h>
#include <brasa_core/failure.hpp>

#include <bit>
#include <cstddef>
#include <cstdint> // IWYU pragma: keep
#include <cstdlib>
#include <cstring>
#include <type_traits>

#if defined(_WIN32)
#include <malloc.h> // IWYU pragma: keep
#endif

namespace brasa::memory {
    static_assert(std::is_standard_layout_v<Allocator>);
    static_assert(sizeof(Allocator) == sizeof(brasa_allocator_t) && alignof(Allocator) == alignof(brasa_allocator_t));

    namespace {
        class DefaultAllocator final : public AllocatorImpl<DefaultAllocator> {
        public:
#if defined(_WIN32)
            static void* do_allocate(std::size_t size, std::size_t alignment) noexcept { return _aligned_malloc(size, alignment); }

            static void* do_reallocate(void* pointer, std::size_t, std::size_t new_size, std::size_t alignment) noexcept {
                return _aligned_realloc(pointer, new_size, alignment);
            }

            static void do_deallocate(void* pointer, std::size_t, std::size_t) noexcept { _aligned_free(pointer); }
#else
            static void* do_allocate(std::size_t size, std::size_t alignment) noexcept {
                if (alignment <= alignof(std::max_align_t))
                    return std::malloc(malloc_size(size, alignment));

                if (size > SIZE_MAX - (alignment - 1))
                    return nullptr;

                // `std::aligned_alloc()` requires a size that is a multiple of the alignment.
                return std::aligned_alloc(alignment, (size + alignment - 1) & ~(alignment - 1));
            }

            static void* do_reallocate(void* pointer, std::size_t old_size, std::size_t new_size, std::size_t alignment) noexcept {
                if (alignment <= alignof(std::max_align_t))
                    return std::realloc(pointer, malloc_size(new_size, alignment));

                void* block = do_allocate(new_size, alignment);
                if (block == nullptr)
                    return nullptr;

                // SAFETY: both blocks are live, distinct, and at least min(old_size, new_size) bytes long.
                std::memcpy(block, pointer, old_size < new_size ? old_size : new_size);
                std::free(pointer);
                return block;
            }

            static void do_deallocate(void* pointer, std::size_t, std::size_t) noexcept { std::free(pointer); }

        private:
            // `std::malloc()` only has to align a block for objects that fit in it, so a block smaller than its alignment is rounded up.
            static std::size_t malloc_size(std::size_t size, std::size_t alignment) noexcept { return size < alignment ? alignment : size; }
#endif
        };

        constinit DefaultAllocator g_default_allocator;

        [[noreturn]] void fail_out_of_memory(std::size_t size, std::size_t alignment) noexcept {
            fail({.kind = FailureKind::OutOfMemory, .message = "allocation failed", .size = size, .alignment = alignment});
        }

        void* try_allocate(const brasa_allocator_t& allocator, std::size_t size, std::size_t alignment) noexcept {
            BRASA_PRECONDITION(std::has_single_bit(alignment), "alignment must be a power of two");
            return size != 0 ? allocator.allocate(allocator.context, size, alignment) : nullptr;
        }

        void deallocate(const brasa_allocator_t& allocator, void* pointer, std::size_t size, std::size_t alignment) noexcept {
            BRASA_PRECONDITION(std::has_single_bit(alignment), "alignment must be a power of two");
            if (pointer != nullptr)
                allocator.deallocate(allocator.context, pointer, size, alignment);
        }

        void* try_reallocate(
            const brasa_allocator_t& allocator,
            void* pointer,
            std::size_t old_size,
            std::size_t new_size,
            std::size_t alignment
        ) noexcept {
            if (pointer == nullptr)
                return try_allocate(allocator, new_size, alignment);

            if (new_size == 0) {
                deallocate(allocator, pointer, old_size, alignment);
                return nullptr;
            }

            BRASA_PRECONDITION(std::has_single_bit(alignment), "alignment must be a power of two");
            return allocator.reallocate(allocator.context, pointer, old_size, new_size, alignment);
        }

        void* checked(void* block, std::size_t size, std::size_t alignment) noexcept {
            if (block == nullptr && size != 0)
                fail_out_of_memory(size, alignment);

            return block;
        }
    }

    void* Allocator::allocate(std::size_t size, std::size_t alignment) noexcept {
        return checked(memory::try_allocate(m_functions, size, alignment), size, alignment);
    }

    void* Allocator::try_allocate(std::size_t size, std::size_t alignment) noexcept {
        return memory::try_allocate(m_functions, size, alignment);
    }

    void* Allocator::reallocate(void* pointer, std::size_t old_size, std::size_t new_size, std::size_t alignment) noexcept {
        return checked(memory::try_reallocate(m_functions, pointer, old_size, new_size, alignment), new_size, alignment);
    }

    void* Allocator::try_reallocate(void* pointer, std::size_t old_size, std::size_t new_size, std::size_t alignment) noexcept {
        return memory::try_reallocate(m_functions, pointer, old_size, new_size, alignment);
    }

    void Allocator::deallocate(void* pointer, std::size_t size, std::size_t alignment) noexcept {
        memory::deallocate(m_functions, pointer, size, alignment);
    }

    Allocator& default_allocator() noexcept {
        return g_default_allocator;
    }
}

namespace {
    const brasa_allocator_t& table_or_default(const brasa_allocator_t* allocator) noexcept {
        return allocator != nullptr ? *allocator : *brasa_default_allocator();
    }
}

const brasa_allocator_t* brasa_default_allocator(void) {
    return brasa::memory::default_allocator().c();
}

void* brasa_allocate(const brasa_allocator_t* allocator, size_t size, size_t alignment) {
    return brasa::memory::checked(brasa::memory::try_allocate(table_or_default(allocator), size, alignment), size, alignment);
}

void* brasa_reallocate(const brasa_allocator_t* allocator, void* pointer, size_t old_size, size_t new_size, size_t alignment) {
    void* block = brasa::memory::try_reallocate(table_or_default(allocator), pointer, old_size, new_size, alignment);
    return brasa::memory::checked(block, new_size, alignment);
}

void brasa_deallocate(const brasa_allocator_t* allocator, void* pointer, size_t size, size_t alignment) {
    brasa::memory::deallocate(table_or_default(allocator), pointer, size, alignment);
}
