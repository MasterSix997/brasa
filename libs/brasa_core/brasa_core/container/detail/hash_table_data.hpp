#pragma once

#include <brasa_core/container/detail/vector_buffer.hpp>
#include <brasa_core/export.h>
#include <brasa_core/memory/allocator.hpp>

#include <cstdint>

namespace brasa::detail {
    /// The fields of a hash table. All zeros is an empty table.
    ///
    /// The block has room for `capacity` entries, followed by one control byte per entry and `END_CONTROL`.
    /// A control byte is zero if its entry is empty. Otherwise, it has some bits of the hash of the key.
    /// A search compares it first, so it rejects most of the other keys without reading their entries.
    ///
    /// `capacity` is zero or a power of two. At least a quarter of the entries are empty, so every search finds an empty entry and ends.
    struct HashTableData {
        void* entries = nullptr;
        std::uint32_t size = 0;
        std::uint32_t capacity = 0;
        memory::Allocator* allocator = nullptr;
    };

    /// The last byte of the block. It is not zero, so an iteration that skips empty entries stops there.
    inline constexpr std::uint8_t END_CONTROL = 1;

    /// The entry where the search for a key starts, and the control byte that the entry of this key has.
    struct HashPosition {
        std::uint32_t index;
        std::uint8_t control;
    };

    [[nodiscard]] constexpr HashPosition hash_position(std::uint64_t hash, std::uint32_t capacity) noexcept {
        // The constant is 2^64 divided by the golden ratio.
        // Multiplying by it makes every bit of the hash affect the high bits, which are the ones used below.
        const std::uint64_t mixed = hash * 0x9e3779b97f4a7c15u;
        // `capacity` is a power of two, so the upper half of the product has the highest bits of `mixed`, which are the index.
        // The lower half starts with the bits that follow them, which are used in the control byte.
        const std::uint64_t scaled = (mixed >> 32) * capacity;
        const std::uint32_t next_bits = static_cast<std::uint32_t>(scaled) >> 25;
        // 0x80 makes the control byte different from zero, which means an empty entry.
        return {.index = static_cast<std::uint32_t>(scaled >> 32), .control = static_cast<std::uint8_t>(next_bits | 0x80)};
    }

    /// Returns the maximum number of entries in a table with this capacity, which leaves a quarter of it empty.
    [[nodiscard]] constexpr std::uint32_t max_hash_table_size(std::uint32_t capacity) noexcept {
        return capacity - capacity / 4;
    }

    /// Returns the hash of the entry at an address.
    using HashEntry = std::uint64_t (*)(const void* entry) noexcept;

    // These functions change the memory block of a hash table and move its entries as bytes. They never construct or destroy entries.
    // They do not depend on the key and value types, so they are compiled once instead of once per type.
    // `size` has 64 bits so that callers can add one to a size without overflow.

    /// Increases the capacity so that the table can hold `size` entries, and moves the entries to their new positions.
    ///
    /// Returns `false` and changes nothing if the allocation fails or `size` is too large.
    ///
    /// @pre `size` is greater than `max_hash_table_size(table.capacity)`.
    [[nodiscard]] BRASA_CORE_API bool try_grow_hash_table(
        HashTableData& table,
        std::uint64_t size,
        ElementLayout entry,
        HashEntry hash_entry
    ) noexcept;

    /// Like `try_grow_hash_table()`, but reports a failure as `FailureKind::OutOfMemory` through `fail()`, which does not return.
    BRASA_CORE_API void grow_hash_table(HashTableData& table, std::uint64_t size, ElementLayout entry, HashEntry hash_entry) noexcept;

    /// Allocates a block for `capacity` empty entries. Reports a failure like `grow_hash_table()`.
    ///
    /// @pre The table has no block. `capacity` is the capacity of another table with the same entry type, and is not zero.
    BRASA_CORE_API void allocate_hash_table(HashTableData& table, std::uint32_t capacity, ElementLayout entry) noexcept;

    /// Frees the block and sets the size and capacity to zero. Does not destroy the entries.
    BRASA_CORE_API void free_hash_table(HashTableData& table, ElementLayout entry) noexcept;

    /// Reports a key that is already in the map, passed to `HashMap::insert_new()`, through `fail()`.
    [[noreturn]] BRASA_CORE_API void fail_duplicate_key() noexcept;
}
