#include <brasa_core/container/detail/hash_table_data.hpp>

#include <brasa_core/container/detail/vector_buffer.hpp>
#include <brasa_core/failure.hpp>
#include <brasa_core/memory/allocator.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace brasa::detail {
    namespace {
        constexpr std::uint32_t MIN_CAPACITY = 8;
        constexpr std::uint32_t MAX_CAPACITY = std::uint32_t{1} << 31;

        // Returns zero if no capacity is large enough.
        std::uint32_t capacity_for(std::uint64_t size, std::uint32_t current) noexcept {
            std::uint32_t capacity = current != 0 ? current : MIN_CAPACITY;
            while (size > max_hash_table_size(capacity)) {
                if (capacity == MAX_CAPACITY)
                    return 0;

                capacity *= 2;
            }

            return capacity;
        }

        // Each entry has a control byte, and the last byte of the block is `END_CONTROL`.
        std::size_t block_size(std::uint32_t capacity, ElementLayout entry) noexcept {
            return std::size_t{capacity} * (entry.size + 1) + 1;
        }

        bool is_valid_capacity(std::uint32_t capacity, ElementLayout entry) noexcept {
            return capacity != 0 && capacity <= (SIZE_MAX - 1) / (entry.size + 1);
        }

        bool try_allocate_block(HashTableData& table, std::uint32_t capacity, ElementLayout entry) noexcept {
            if (!is_valid_capacity(capacity, entry))
                return false;

            void* const block = memory::allocator_or_default(table.allocator).try_allocate(block_size(capacity, entry), entry.alignment);
            if (block == nullptr)
                return false;

            auto* const controls = static_cast<std::uint8_t*>(block) + std::size_t{capacity} * entry.size;
            std::memset(controls, 0, capacity);
            controls[capacity] = END_CONTROL;
            table.entries = block;
            table.capacity = capacity;
            return true;
        }

        [[noreturn]] void fail_to_allocate(std::uint32_t capacity, ElementLayout entry) noexcept {
            const bool fits = is_valid_capacity(capacity, entry);
            fail(
                {
                    .kind = FailureKind::OutOfMemory,
                    .message = "hash table cannot grow",
                    .size = fits ? block_size(capacity, entry) : SIZE_MAX,
                    .alignment = entry.alignment,
                }
            );
        }
    }

    bool try_grow_hash_table(HashTableData& table, std::uint64_t size, ElementLayout entry, HashEntry hash_entry) noexcept {
        HashTableData grown = {.entries = nullptr, .size = table.size, .capacity = 0, .allocator = table.allocator};
        if (!try_allocate_block(grown, capacity_for(size, table.capacity), entry))
            return false;

        const auto* const old_entries = static_cast<const std::byte*>(table.entries);
        const auto* const old_controls = reinterpret_cast<const std::uint8_t*>(old_entries + std::size_t{table.capacity} * entry.size);
        auto* const entries = static_cast<std::byte*>(grown.entries);
        auto* const controls = reinterpret_cast<std::uint8_t*>(entries + std::size_t{grown.capacity} * entry.size);
        const std::uint32_t mask = grown.capacity - 1;

        for (std::uint32_t index = 0; index < table.capacity; ++index) {
            if (old_controls[index] == 0)
                continue;

            const std::byte* const source = old_entries + std::size_t{index} * entry.size;
            const HashPosition position = hash_position(hash_entry(source), grown.capacity);
            std::uint32_t target = position.index;
            while (controls[target] != 0)
                target = (target + 1) & mask;

            // SAFETY: the entries are trivially relocatable, and the old block is freed without destroying them.
            std::memcpy(entries + std::size_t{target} * entry.size, source, entry.size);
            controls[target] = position.control;
        }

        if (table.entries != nullptr)
            free_hash_table(table, entry);

        table = grown;
        return true;
    }

    void grow_hash_table(HashTableData& table, std::uint64_t size, ElementLayout entry, HashEntry hash_entry) noexcept {
        if (!try_grow_hash_table(table, size, entry, hash_entry))
            fail_to_allocate(capacity_for(size, table.capacity), entry);
    }

    void allocate_hash_table(HashTableData& table, std::uint32_t capacity, ElementLayout entry) noexcept {
        if (!try_allocate_block(table, capacity, entry))
            fail_to_allocate(capacity, entry);
    }

    void free_hash_table(HashTableData& table, ElementLayout entry) noexcept {
        memory::allocator_or_default(table.allocator).deallocate(table.entries, block_size(table.capacity, entry), entry.alignment);
        table.entries = nullptr;
        table.size = 0;
        table.capacity = 0;
    }

    void fail_duplicate_key() noexcept {
        fail({.kind = FailureKind::Precondition, .message = "key is already in the hash map"});
    }
}
