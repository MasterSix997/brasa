#pragma once

#include <brasa_core/container/detail/hash_table.hpp>
#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/hash/default_hash.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/type/relocatable.hpp>

#include <cstdint>
#include <type_traits>
#include <utility>

namespace brasa {
    namespace detail {
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
// The padding between a key and a value with a larger alignment is expected.
#pragma warning(disable : 4324)
#endif
        template<typename Key, typename Value>
        struct MapEntry {
            // The value comes first so that a key is moved only after the constructor of the value succeeds.
            Value value;
            Key key;
        };
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#endif
    }

    /// @brief Associates each key with one value.
    ///
    /// A default-constructed `HashMap` is empty and uses the default allocator, and so does one whose bytes are all zero.
    /// Memory is allocated only when entries are added or `reserve()` is called.
    ///
    /// `Hash` hashes the keys and `==` compares them. `DefaultHash` describes what a hash type must provide.
    /// The functions that receive a key take a `const Key&` or, if `Hash` declares it, a `Hash::Lookup`.
    /// The key can be one that is stored in the map itself.
    ///
    /// For texts, `Lookup` is a `StringView`, so a `HashMap<String, int>` can be searched without creating a `String`.
    /// A `String` created to store a new key uses the allocator of the map. A `String` moved to the map keeps its own.
    ///
    /// The order of iteration is not specified, but the same operations in the same order always produce the same order.
    /// This is not true if the keys are pointers, because the addresses can change between executions.
    ///
    /// Adding an entry can move all the others, and removing one can move some of them.
    /// The map moves its entries by copying their bytes, without running move constructors or destructors.
    /// `Key` and `Value` must therefore be trivially relocatable, as declared by `is_trivially_relocatable`.
    ///
    /// Copies are explicit, through `copy()`.
    /// Moving a `HashMap` transfers its block and allocator. The source is left empty, keeps its allocator and can be used again.
    ///
    /// If an allocation fails, the map reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
    /// `try_reserve()` returns `false` instead.
    ///
    /// If a constructor of `Key` or `Value` throws while an entry is added, the map keeps the entries it had and the exception propagates.
    /// The capacity does not change.
    ///
    /// Unlike `Vector` and `String`, `HashMap` has no C type, because the layout of its memory block is not part of the API.
    template<typename Key, typename Value, typename Hash = DefaultHash<Key>>
    class HashMap {
        using StoredEntry = detail::MapEntry<Key, Value>;
        using Table = detail::HashTable<StoredEntry, Key, Hash>;
        using Lookup = Table::Lookup;

        // Moving a trivially copyable key is the same as copying it, so those keys do not need the functions that receive a `Key&&`.
        static constexpr bool MOVES_KEYS = !std::is_trivially_copyable_v<Key>;

    public:
        /// @brief Refers to an entry during iteration, as in `for (auto [key, value] : map)`.
        ///
        /// The value can be changed through it. The references are valid until an entry is added or removed.
        struct Entry {
            const Key& key;
            Value& value;
        };

        /// @brief Refers to an entry during iteration over a `const` map.
        ///
        /// Unlike in `Entry`, the value is read-only.
        struct ConstEntry {
            const Key& key;
            const Value& value;
        };

        /// @brief Holds the result of the functions that add an entry.
        ///
        /// `value` is the value that the key has in the map after the call, and is valid until an entry is added or removed.
        /// `inserted` is `false` if the key was already in the map.
        struct Slot {
            Value& value;
            bool inserted;
        };

        using Iterator = detail::HashIterator<StoredEntry, Entry>;
        using ConstIterator = detail::HashIterator<StoredEntry, ConstEntry>;

        constexpr HashMap() noexcept = default;

        /// @brief Creates an empty map that uses `allocator`.
        ///
        /// Does not allocate memory.
        ///
        /// @param allocator Allocates the memory of the entries. If null, the default allocator is used.
        /// @pre `allocator` outlives the map, even if the entries are moved to another map.
        explicit HashMap(memory::Allocator* allocator) noexcept
            : m_table(allocator) {}

        /// @brief Returns a copy of the map that uses the same allocator and has the same order of iteration.
        ///
        /// Each key and value is copied with its copy constructor or, if it has none, with its own `copy()`.
        [[nodiscard]] HashMap copy() const
            requires(CopyableElement<Key> && CopyableElement<Value>)
        {
            return copy(allocator());
        }

        /// @brief Returns a copy of the map that uses `allocator` and has the same order of iteration.
        ///
        /// Each key and value is copied with its copy constructor or, if it has none, with its own `copy()`.
        /// `allocator` is not passed to them, so keys and values that are containers keep their own allocators in the copy.
        ///
        /// @param allocator Allocates the memory of the copy. If null, the default allocator is used.
        /// @pre `allocator` outlives the copy, even if the entries are moved to another map.
        [[nodiscard]] HashMap copy(memory::Allocator* allocator) const
            requires(CopyableElement<Key> && CopyableElement<Value>)
        {
            HashMap result(allocator);
            result.m_table.copy_from(m_table, [](const StoredEntry& entry) {
                return StoredEntry{.value = detail::copy_element(entry.value), .key = detail::copy_element(entry.key)};
            });
            return result;
        }

        [[nodiscard]] std::uint32_t size() const noexcept { return m_table.data().size; }

        [[nodiscard]] bool empty() const noexcept { return size() == 0; }

        /// @brief Returns the number of entries that the map can hold without a new allocation.
        [[nodiscard]] std::uint32_t capacity() const noexcept { return detail::max_hash_table_size(m_table.data().capacity); }

        /// @brief Returns the allocator of the map, or `nullptr` for the default allocator.
        [[nodiscard]] memory::Allocator* allocator() const noexcept { return m_table.data().allocator; }

        /// @brief Finds the value of `key`.
        ///
        /// @return The value, valid until an entry is added or removed, or `nullptr` if the key is not in the map.
        [[nodiscard]] Value* find(Lookup key) noexcept {
            StoredEntry* const entry = m_table.find(key);
            return entry != nullptr ? &entry->value : nullptr;
        }

        /// @brief Finds the value of `key`.
        ///
        /// @return The value, valid until an entry is added or removed, or `nullptr` if the key is not in the map.
        [[nodiscard]] const Value* find(Lookup key) const noexcept {
            const StoredEntry* const entry = m_table.find(key);
            return entry != nullptr ? &entry->value : nullptr;
        }

        [[nodiscard]] bool contains(Lookup key) const noexcept { return m_table.find(key) != nullptr; }

        /// @brief Adds an entry, or does nothing if the key is already in the map.
        ///
        /// @param key The key to add. Copied only if it is not in the map yet.
        /// @param value The value to add. Discarded if the key is already in the map.
        /// @return The value of the key in the map and whether the entry was added.
        /// @note Invalidates: pointers, references and iterators to all entries, if an entry is added.
        Slot insert(Lookup key, Value value) { return add(key, FromLookup{key}, FromValue{value}); }

        /// @brief Adds an entry, or does nothing if the key is already in the map.
        ///
        /// @param key The key to add. Moved only if it is not in the map yet.
        /// @param value The value to add. Discarded if the key is already in the map.
        /// @return The value of the key in the map and whether the entry was added.
        /// @note Invalidates: pointers, references and iterators to all entries, if an entry is added.
        Slot insert(Key&& key, Value value)
            requires MOVES_KEYS
        {
            return add(static_cast<Lookup>(key), FromKey{key}, FromValue{value});
        }

        /// @brief Adds an entry whose key is not in the map yet.
        ///
        /// @return The value in the map, valid until an entry is added or removed.
        /// @pre `key` is not in the map. This is checked in every build, including when `NDEBUG` is defined.
        /// @note Invalidates: pointers, references and iterators to all entries.
        Value& insert_new(Lookup key, Value value) { return check_new(insert(key, std::move(value))); }

        /// @brief Adds an entry whose key is not in the map yet, moving `key` to the map.
        ///
        /// @return The value in the map, valid until an entry is added or removed.
        /// @pre `key` is not in the map. This is checked in every build, including when `NDEBUG` is defined.
        /// @note Invalidates: pointers, references and iterators to all entries.
        Value& insert_new(Key&& key, Value value)
            requires MOVES_KEYS
        {
            return check_new(insert(std::move(key), std::move(value)));
        }

        /// @brief Adds an entry, or replaces the value if the key is already in the map.
        ///
        /// @param key The key to add. Copied only if it is not in the map yet.
        /// @param value The new value of the key.
        /// @return The value of the key in the map and whether the entry was added.
        /// @note Invalidates: pointers, references and iterators to all entries, if an entry is added.
        Slot insert_or_assign(Lookup key, Value value) { return assign_existing(add(key, FromLookup{key}, FromValue{value}), value); }

        /// @brief Adds an entry, or replaces the value if the key is already in the map.
        ///
        /// @param key The key to add. Moved only if it is not in the map yet.
        /// @param value The new value of the key.
        /// @return The value of the key in the map and whether the entry was added.
        /// @note Invalidates: pointers, references and iterators to all entries, if an entry is added.
        Slot insert_or_assign(Key&& key, Value value)
            requires MOVES_KEYS
        {
            return assign_existing(add(static_cast<Lookup>(key), FromKey{key}, FromValue{value}), value);
        }

        /// @brief Finds the value of `key`, or adds one constructed from `args` if the key is not in the map.
        ///
        /// Unlike `insert()`, constructs a value only if the entry is added.
        ///
        /// @param key The key to find or add. Copied only if it is not in the map yet.
        /// @param args Arguments forwarded to the constructor of `Value`. They can refer to entries of this map.
        /// @return The value of the key in the map and whether the entry was added.
        /// @note Invalidates: pointers, references and iterators to all entries, if an entry is added.
        template<typename... Args>
        Slot find_or_emplace(Lookup key, Args&&... args) {
            return add(key, FromLookup{key}, [&]() -> Value { return Value(std::forward<Args>(args)...); });
        }

        /// @brief Finds the value of `key`, or adds one constructed from `args` if the key is not in the map.
        ///
        /// Unlike `insert()`, constructs a value only if the entry is added.
        ///
        /// @param key The key to find or add. Moved only if it is not in the map yet.
        /// @param args Arguments forwarded to the constructor of `Value`. They can refer to entries of this map.
        /// @return The value of the key in the map and whether the entry was added.
        /// @note Invalidates: pointers, references and iterators to all entries, if an entry is added.
        template<typename... Args>
            requires MOVES_KEYS
        Slot find_or_emplace(Key&& key, Args&&... args) {
            return add(static_cast<Lookup>(key), FromKey{key}, [&]() -> Value { return Value(std::forward<Args>(args)...); });
        }

        /// @brief Removes the entry of `key`.
        ///
        /// @return `false` if the key is not in the map.
        /// @note Invalidates: pointers, references and iterators to all entries, if an entry is removed.
        bool erase(Lookup key) noexcept { return m_table.erase(key); }

        /// @brief Removes every entry for which `predicate(key, value)` returns `true`.
        ///
        /// @param predicate Called once for each entry, with a `const Key&` and a `Value&`. It must not add or remove entries.
        /// @return The number of entries removed.
        /// @note Invalidates: pointers, references and iterators to all entries, if an entry is removed.
        template<typename Predicate>
        std::uint32_t erase_if(Predicate predicate) {
            return m_table.erase_if([&](StoredEntry& entry) -> bool { return predicate(std::as_const(entry.key), entry.value); });
        }

        /// @brief Removes all entries but keeps the capacity.
        void clear() noexcept { m_table.clear(); }

        /// @brief Removes all entries and frees the memory.
        ///
        /// Unlike `clear()`, does not keep the capacity. The map keeps its allocator and can be used again.
        void reset() noexcept { m_table.reset(); }

        /// @brief Makes room for at least `size` entries in total.
        ///
        /// Does nothing if the map already has that capacity.
        /// Until the map has more than `size` entries, adding one does not allocate memory for the map.
        /// Keys and values that own memory, such as `String`, still allocate their own.
        ///
        /// @note Invalidates: pointers, references and iterators to all entries, if the capacity changes.
        void reserve(std::uint32_t size) { m_table.reserve(size); }

        /// @brief Makes room for at least `size` entries like `reserve()`, but returns `false` on failure instead of calling `fail()`.
        ///
        /// @return `false` if the allocation fails. The map is then unchanged.
        /// @note Invalidates: pointers, references and iterators to all entries, if the capacity changes.
        [[nodiscard]] bool try_reserve(std::uint32_t size) noexcept { return m_table.try_reserve(size); }

        [[nodiscard]] Iterator begin() noexcept { return m_table.template begin<Entry>(); }

        [[nodiscard]] Iterator end() noexcept { return m_table.template end<Entry>(); }

        [[nodiscard]] ConstIterator begin() const noexcept { return m_table.template begin<ConstEntry>(); }

        [[nodiscard]] ConstIterator end() const noexcept { return m_table.template end<ConstEntry>(); }

    private:
        struct FromLookup {
            Lookup key;
        };

        struct FromKey {
            Key& key;
        };

        struct FromValue {
            Value& value;

            Value operator()() const { return std::move(value); }
        };

        Key make_key(FromLookup source) const { return detail::make_key<Key, Hash>(source.key, allocator()); }

        static Key make_key(FromKey source) { return std::move(source.key); }

        template<typename KeySource, typename MakeValue>
        Slot add(Lookup key, KeySource key_source, MakeValue make_value) {
            const auto added = m_table.find_or_add(key, [&] { return StoredEntry{.value = make_value(), .key = make_key(key_source)}; });
            return {.value = added.entry.value, .inserted = added.inserted};
        }

        static Value& check_new(Slot slot) noexcept {
            if (!slot.inserted)
                detail::fail_duplicate_key();

            return slot.value;
        }

        // `value` was moved to the map only if the entry was added.
        static Slot assign_existing(Slot slot, Value& value) {
            if (!slot.inserted)
                slot.value = std::move(value);

            return slot;
        }

        Table m_table;
    };

    template<typename Key, typename Value, typename Hash>
    struct is_trivially_relocatable<HashMap<Key, Value, Hash>> : std::true_type {};

    template<typename Key, typename Value, typename Hash>
    struct is_zero_constructible<HashMap<Key, Value, Hash>> : std::true_type {};
}
