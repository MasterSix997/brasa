#pragma once

#include <brasa_core/container/detail/hash_table_data.hpp>
#include <brasa_core/container/detail/vector_buffer.hpp>
#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/memory/detail/bytes.hpp>
#include <brasa_core/type/relocatable.hpp>

#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>

namespace brasa::detail {
    /// The type of the keys that the functions of the containers receive: `Hash::Lookup` if the hash declares it, or `const Key&`.
    template<typename Key, typename Hash>
    struct HashLookup {
        using Type = const Key&;
        static constexpr bool IS_CUSTOM = false;
    };

    template<typename Key, typename Hash>
        requires requires { typename Hash::Lookup; }
    struct HashLookup<Key, Hash> {
        using Type = Hash::Lookup;
        static constexpr bool IS_CUSTOM = true;
    };

    /// Creates the key stored in a new entry.
    ///
    /// If the key is created from a `Hash::Lookup` and its constructor accepts an allocator, it uses the allocator of the container.
    /// This is the case of a `String` created from a `StringView`.
    template<typename Key, typename Hash>
    [[nodiscard]] Key make_key(typename HashLookup<Key, Hash>::Type key, [[maybe_unused]] memory::Allocator* allocator) {
        using Lookup = HashLookup<Key, Hash>::Type;
        if constexpr (HashLookup<Key, Hash>::IS_CUSTOM && std::is_constructible_v<Key, Lookup, memory::Allocator*>)
            return Key(key, allocator);
        else
            return Key(key);
    }

    /// Iterates over the entries that are not empty.
    ///
    /// `Item` is the type returned by `operator*`: a reference to the key, or a struct with references to the key and the value.
    template<typename Entry, typename Item>
    class HashIterator {
    public:
        HashIterator() noexcept = default;

        HashIterator(Entry* entry, const std::uint8_t* control) noexcept
            : m_entry(entry)
            , m_control(control) {
            skip_empty();
        }

        [[nodiscard]] Item operator*() const noexcept {
            if constexpr (std::is_reference_v<Item>)
                return m_entry->key;
            else
                return Item{m_entry->key, m_entry->value};
        }

        HashIterator& operator++() noexcept {
            ++m_entry;
            ++m_control;
            skip_empty();
            return *this;
        }

        [[nodiscard]] bool operator==(const HashIterator& other) const noexcept { return m_control == other.m_control; }

    private:
        // `END_CONTROL` stops the loop. `m_control` is null in a table without a block.
        void skip_empty() noexcept {
            if (m_control == nullptr)
                return;

            while (*m_control == 0) {
                ++m_entry;
                ++m_control;
            }
        }

        Entry* m_entry = nullptr;
        const std::uint8_t* m_control = nullptr;
    };

    /// @brief Implements `HashMap` and `HashSet`: a hash table with open addressing and linear search.
    ///
    /// `Entry` has the member `key` and, in a map, `value`.
    /// Growing the table and removing an entry move other entries by copying their bytes.
    ///
    /// The hash of a key gives the entry where its search starts. The search continues through the following entries,
    /// returning to the first one after the last, and stops at the key or at an empty entry.
    /// An empty entry between the start and the key would therefore hide the key, so no function can leave one there.
    template<typename Entry, typename Key, typename Hash>
    class HashTable {
    public:
        using Lookup = HashLookup<Key, Hash>::Type;

        struct Added {
            Entry& entry;
            bool inserted;
        };

        constexpr HashTable() noexcept = default;

        explicit HashTable(memory::Allocator* allocator) noexcept
            : m_data{.entries = nullptr, .size = 0, .capacity = 0, .allocator = allocator} {}

        HashTable(const HashTable&) = delete;
        HashTable& operator=(const HashTable&) = delete;

        HashTable(HashTable&& other) noexcept
            : m_data(other.m_data) {
            other.m_data = {.entries = nullptr, .size = 0, .capacity = 0, .allocator = other.m_data.allocator};
        }

        HashTable& operator=(HashTable&& other) noexcept {
            HashTable taken(std::move(other));
            std::swap(m_data, taken.m_data);
            return *this;
        }

        ~HashTable() { reset(); }

        [[nodiscard]] const HashTableData& data() const noexcept { return m_data; }

        [[nodiscard]] Entry* find(Lookup key) const noexcept {
            if (m_data.size == 0)
                return nullptr;

            const Search result = search(key, Hash{}(key));
            return result.found ? entries() + result.index : nullptr;
        }

        /// Returns the entry of `key`. If there is none, adds the `Entry` returned by `create()`.
        ///
        /// `create()` is called only in that case, before any entry moves.
        /// `key` and the references used by `create()` can therefore refer to entries of this table.
        template<typename Create>
        Added find_or_add(Lookup key, Create create) {
            check_entry();
            const std::uint64_t hash = Hash{}(key);
            Search place = {.index = 0, .control = 0, .found = false};
            if (m_data.capacity != 0) {
                place = search(key, hash);
                if (place.found)
                    return {.entry = entries()[place.index], .inserted = false};
            }

            if (m_data.size < max_hash_table_size(m_data.capacity)) {
                // The entry is empty until its control byte changes, so there is nothing to undo if `create()` throws.
                Entry* const entry = ::new (static_cast<void*>(entries() + place.index)) Entry(create());
                controls()[place.index] = place.control;
                ++m_data.size;
                return {.entry = *entry, .inserted = true};
            }

            // `create()` can read entries of this table, so it runs before they move.
            alignas(Entry) std::byte storage[sizeof(Entry)];
            ::new (static_cast<void*>(storage)) Entry(create());
            grow_hash_table(m_data, std::uint64_t{m_data.size} + 1, ELEMENT_LAYOUT<Entry>, &hash_entry);
            const HashPosition position = hash_position(hash, m_data.capacity);
            const std::uint32_t index = find_empty(position.index);
            Entry* const entry = entries() + index;
            // SAFETY: the entry is trivially relocatable, and the object in `storage` is never used or destroyed again.
            copy_bytes(entry, storage, sizeof(Entry));
            controls()[index] = position.control;
            ++m_data.size;
            return {.entry = *entry, .inserted = true};
        }

        bool erase(Lookup key) noexcept {
            Entry* const entry = find(key);
            if (entry == nullptr)
                return false;

            erase_at(static_cast<std::uint32_t>(entry - entries()));
            return true;
        }

        template<typename Predicate>
        std::uint32_t erase_if(Predicate predicate) {
            const std::uint32_t old_size = m_data.size;
            if (old_size == 0)
                return 0;

            // Removing an entry can move back the ones after it, up to the next empty entry.
            // The loop starts after an empty entry, so only entries that were not visited yet can move to the current position.
            const std::uint32_t mask = m_data.capacity - 1;
            const std::uint32_t first = find_empty(0);
            for (std::uint32_t step = 1; step < m_data.capacity;) {
                const std::uint32_t index = (first + step) & mask;
                if (controls()[index] != 0 && predicate(entries()[index]))
                    erase_at(index);
                else
                    ++step;
            }

            return old_size - m_data.size;
        }

        void clear() noexcept {
            if (m_data.size == 0)
                return;

            destroy_entries();
            zero_bytes(controls(), m_data.capacity);
            m_data.size = 0;
        }

        void reset() noexcept {
            if (m_data.entries == nullptr)
                return;

            destroy_entries();
            free_hash_table(m_data, ELEMENT_LAYOUT<Entry>);
        }

        void reserve(std::uint32_t size) {
            check_entry();
            if (size > max_hash_table_size(m_data.capacity))
                grow_hash_table(m_data, size, ELEMENT_LAYOUT<Entry>, &hash_entry);
        }

        [[nodiscard]] bool try_reserve(std::uint32_t size) noexcept {
            check_entry();
            return size <= max_hash_table_size(m_data.capacity) || try_grow_hash_table(m_data, size, ELEMENT_LAYOUT<Entry>, &hash_entry);
        }

        /// Copies the entries to the same positions, so both tables iterate in the same order.
        ///
        /// @param copy_entry Returns a copy of an entry.
        /// @pre This table has no block.
        template<typename CopyEntry>
        void copy_from(const HashTable& source, CopyEntry copy_entry) {
            check_entry();
            if (source.m_data.size == 0)
                return;

            allocate_hash_table(m_data, source.m_data.capacity, ELEMENT_LAYOUT<Entry>);
            if constexpr (IS_BITWISE_COPYABLE<Entry>) {
                // SAFETY: the entries are trivially copyable. The control bytes are right after them, so they are copied too.
                copy_bytes(m_data.entries, source.m_data.entries, std::size_t{m_data.capacity} * (sizeof(Entry) + 1));
                m_data.size = source.m_data.size;
            } else {
                for (std::uint32_t index = 0; index < m_data.capacity; ++index) {
                    if (source.controls()[index] == 0)
                        continue;

                    ::new (static_cast<void*>(entries() + index)) Entry(copy_entry(source.entries()[index]));
                    controls()[index] = source.controls()[index];
                    ++m_data.size;
                }
            }
        }

        template<typename Item>
        [[nodiscard]] HashIterator<Entry, Item> begin() const noexcept {
            return m_data.capacity != 0 ? HashIterator<Entry, Item>(entries(), controls()) : HashIterator<Entry, Item>();
        }

        template<typename Item>
        [[nodiscard]] HashIterator<Entry, Item> end() const noexcept {
            return m_data.capacity != 0 ? HashIterator<Entry, Item>(entries() + m_data.capacity, controls() + m_data.capacity)
                                        : HashIterator<Entry, Item>();
        }

    private:
        struct Search {
            // The entry of the key or, if `found` is false, the empty entry where it can be added.
            std::uint32_t index;
            std::uint8_t control;
            bool found;
        };

        // `Key` and the value type can be incomplete when the class is instantiated, as in a struct that contains a map of itself.
        // The functions that need the complete types call this check instead.
        static constexpr void check_entry() noexcept {
            static_assert(is_trivially_relocatable_v<Key>, "the keys of a hash table must be trivially relocatable");
            if constexpr (requires(Entry& entry) { entry.value; }) {
                static_assert(is_trivially_relocatable_v<decltype(Entry::value)>, "the values of a hash map must be trivially relocatable");
            }
        }

        static std::uint64_t hash_entry(const void* entry) noexcept {
            return Hash{}(static_cast<Lookup>(static_cast<const Entry*>(entry)->key));
        }

        [[nodiscard]] Entry* entries() const noexcept { return static_cast<Entry*>(m_data.entries); }

        // SAFETY: the control bytes start right after the room for `capacity` entries.
        [[nodiscard]] std::uint8_t* controls() const noexcept { return reinterpret_cast<std::uint8_t*>(entries() + m_data.capacity); }

        /// @pre The table has a block.
        [[nodiscard]] Search search(Lookup key, std::uint64_t hash) const noexcept {
            const HashPosition position = hash_position(hash, m_data.capacity);
            const Entry* const all = entries();
            const std::uint8_t* const control = reinterpret_cast<const std::uint8_t*>(all + m_data.capacity);
            const std::uint32_t mask = m_data.capacity - 1;
            std::uint32_t index = position.index;
            while (control[index] != 0) {
                if (control[index] == position.control && static_cast<Lookup>(all[index].key) == key)
                    return {.index = index, .control = position.control, .found = true};

                index = (index + 1) & mask;
            }

            return {.index = index, .control = position.control, .found = false};
        }

        [[nodiscard]] std::uint32_t find_empty(std::uint32_t index) const noexcept {
            const std::uint8_t* const control = controls();
            const std::uint32_t mask = m_data.capacity - 1;
            while (control[index] != 0)
                index = (index + 1) & mask;

            return index;
        }

        // An empty entry here would hide the keys after it whose search passes through this position.
        // The entries that can fill it are moved back, up to the next empty entry.
        void erase_at(std::uint32_t hole) noexcept {
            Entry* const all = entries();
            std::uint8_t* const control = controls();
            const std::uint32_t mask = m_data.capacity - 1;
            all[hole].~Entry();

            for (std::uint32_t next = (hole + 1) & mask; control[next] != 0; next = (next + 1) & mask) {
                // An entry can move back to the hole only if its search starts at the hole or before it.
                // The mask makes the distances from `start` correct when they go around the end of the table.
                const std::uint32_t start = hash_position(hash_entry(all + next), m_data.capacity).index;
                if (((hole - start) & mask) >= ((next - start) & mask))
                    continue;

                // SAFETY: the entries are trivially relocatable, and the one at `hole` was destroyed or moved.
                copy_bytes(all + hole, all + next, sizeof(Entry));
                control[hole] = control[next];
                hole = next;
            }

            control[hole] = 0;
            --m_data.size;
        }

        void destroy_entries() noexcept {
            if constexpr (!std::is_trivially_destructible_v<Entry>) {
                for (std::uint32_t index = 0; index < m_data.capacity; ++index) {
                    if (controls()[index] != 0)
                        entries()[index].~Entry();
                }
            }
        }

        HashTableData m_data;
    };
}
