#pragma once

#include <cstdint>
#include <string_view>

namespace brasa::core::hash {
    /// @brief FNV-1a 32-bit. constexpr (not consteval)
    /// Resolves at compile time for static ids and at runtime for data-driven names.
    constexpr uint32_t fnv1a_32(std::string_view text) {
        uint32_t hash = 2166136261u;
        for (const char character : text) {
            hash ^= static_cast<uint8_t>(character);
            hash *= 16777619u;
        }
        return hash;
    }

    /// @brief FNV-1a 64-bit. constexpr (not consteval)
    /// resolves at compile time for static ids and at runtime for data-driven names.
    constexpr uint64_t fnv1a_64(std::string_view text) {
        uint64_t hash = 14695981039346656037ull;
        for (const char character : text) {
            hash ^= static_cast<uint8_t>(character);
            hash *= 1099511628211ull;
        }
        return hash;
    }

    /// @brief Hash-combine following the `h = h*31 + hash(field)` idiom.
    constexpr void hash_combine(size_t& seed, size_t value) noexcept {
        seed = seed * 31 + value;
    }
}
