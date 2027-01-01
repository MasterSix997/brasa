#pragma once

#include <cstddef>

#if defined(_MSC_VER) && !defined(__clang__)
extern "C" {
void* __cdecl memcpy(void* destination, const void* source, std::size_t size);
void* __cdecl memmove(void* destination, const void* source, std::size_t size);
void* __cdecl memset(void* destination, int value, std::size_t size);
}
#define BRASA_DETAIL_BYTES(function) ::function
#else
#define BRASA_DETAIL_BYTES(function) __builtin_##function
#endif

// Replacements for the functions of `<cstring>`, which the public headers do not include.
// Unlike the originals, they accept null pointers if `size` is zero.
namespace brasa::detail {
    inline void copy_bytes(void* destination, const void* source, std::size_t size) noexcept {
        if (size != 0)
            BRASA_DETAIL_BYTES(memcpy)(destination, source, size);
    }

    inline void move_bytes(void* destination, const void* source, std::size_t size) noexcept {
        if (size != 0)
            BRASA_DETAIL_BYTES(memmove)(destination, source, size);
    }

    inline void zero_bytes(void* destination, std::size_t size) noexcept {
        if (size != 0)
            BRASA_DETAIL_BYTES(memset)(destination, 0, size);
    }
}

#undef BRASA_DETAIL_BYTES
