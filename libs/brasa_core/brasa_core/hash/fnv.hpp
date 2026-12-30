#pragma once

#include <brasa_core/string_view.hpp>

#include <cstdint>

namespace brasa {
    /// @brief Returns the 64-bit FNV-1a hash of a text.
    ///
    /// The result depends only on the bytes of the text, so it is the same on every platform and can be saved to a file.
    [[nodiscard]] constexpr std::uint64_t fnv1a64(StringView text) noexcept {
        std::uint64_t hash = 14695981039346656037u;
        for (const char character: text) {
            hash ^= static_cast<std::uint8_t>(character);
            hash *= 1099511628211u;
        }

        return hash;
    }

    /// @brief Returns the 64-bit FNV-1a hash of a block of memory.
    ///
    /// The result is the same as for a text with the same bytes.
    ///
    /// @param bytes The first byte of the block. Can be null if `size` is zero.
    /// @param size Size of the block, in bytes.
    /// @pre `bytes` points to at least `size` bytes.
    /// @warning The hash of a struct includes its padding bytes, so two equal structs can have different hashes.
    [[nodiscard]] inline std::uint64_t fnv1a64(const void* bytes, std::uint32_t size) noexcept {
        // SAFETY: `char` can read the bytes of any object.
        return fnv1a64(StringView(static_cast<const char*>(bytes), size));
    }
}
