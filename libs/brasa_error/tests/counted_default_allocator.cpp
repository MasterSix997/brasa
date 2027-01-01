// Compiles the default allocator of `brasa_core` with heap functions that count their calls.
// With it, the cost tests also count what the containers allocate.
// This file defines every symbol of `allocator.cpp`, so the linker does not take the original from the `brasa_core` library.
// A reallocation counts as one allocation and one release, so both totals are equal if nothing leaks.

#include <cstddef>
#include <cstdlib>

#if defined(_WIN32)
#include <malloc.h>
#endif

namespace brasa::err::testing {
    void count_allocation() noexcept;
    void count_release() noexcept;
}

namespace {
#if defined(_WIN32)
    void* counted_aligned_malloc(std::size_t size, std::size_t alignment) noexcept {
        brasa::err::testing::count_allocation();
        return _aligned_malloc(size, alignment);
    }

    void* counted_aligned_realloc(void* block, std::size_t size, std::size_t alignment) noexcept {
        brasa::err::testing::count_allocation();
        brasa::err::testing::count_release();
        return _aligned_realloc(block, size, alignment);
    }

    void counted_aligned_free(void* block) noexcept {
        brasa::err::testing::count_release();
        _aligned_free(block);
    }
#else
    void* counted_malloc(std::size_t size) noexcept {
        brasa::err::testing::count_allocation();
        return std::malloc(size);
    }

    void* counted_aligned_alloc(std::size_t alignment, std::size_t size) noexcept {
        brasa::err::testing::count_allocation();
        return std::aligned_alloc(alignment, size);
    }

    void* counted_realloc(void* block, std::size_t size) noexcept {
        brasa::err::testing::count_allocation();
        brasa::err::testing::count_release();
        return std::realloc(block, size);
    }

    void counted_free(void* block) noexcept {
        brasa::err::testing::count_release();
        std::free(block);
    }
#endif
}

#if defined(_WIN32)
#define _aligned_malloc counted_aligned_malloc
#define _aligned_realloc counted_aligned_realloc
#define _aligned_free counted_aligned_free
#else
// The macros below also change `std::malloc()` into `std::counted_malloc()`, so the replacements must exist in `std` too.
namespace std {
    using ::counted_aligned_alloc;
    using ::counted_free;
    using ::counted_malloc;
    using ::counted_realloc;
}

#define malloc counted_malloc
#define aligned_alloc counted_aligned_alloc
#define realloc counted_realloc
#define free counted_free
#endif

// The headers that declare the heap functions are included at the top of this file, before the macros that rename them.
// `allocator.cpp` includes the same headers, but they are not read a second time, so the macros do not affect them.
#include <brasa_core/memory/allocator.cpp>
