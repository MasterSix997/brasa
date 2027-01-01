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
        template<typename Key>
        struct SetEntry {
            Key key;
        };
    }

    /// @brief Holds a set of keys, without repetition.
    ///
    /// A `HashSet` is a `HashMap` without values. What `HashMap` describes about `Hash` and `Lookup`, the order of iteration, memory,
    /// copies, moves and failures is also true for `HashSet`.
    ///
    /// Adding a key can move all the others, and removing one can move some of them. `Key` must be trivially relocatable.
    template<typename Key, typename Hash = DefaultHash<Key>>
    class HashSet {
        using StoredEntry = detail::SetEntry<Key>;
        using Table = detail::HashTable<StoredEntry, Key, Hash>;
        using Lookup = Table::Lookup;

    public:
        using ConstIterator = detail::HashIterator<StoredEntry, const Key&>;

        constexpr HashSet() noexcept = default;

        /// @brief Creates an empty set that uses `allocator`.
        ///
        /// Does not allocate memory.
        ///
        /// @param allocator Allocates the memory of the keys. If null, the default allocator is used.
        /// @pre `allocator` outlives the set, even if the keys are moved to another set.
        explicit HashSet(memory::Allocator* allocator) noexcept
            : m_table(allocator) {}

        /// @brief Returns a copy of the set that uses the same allocator and has the same order of iteration.
        ///
        /// Each key is copied with its copy constructor or, if it has none, with its own `copy()`.
        [[nodiscard]] HashSet copy() const
            requires CopyableElement<Key>
        {
            return copy(allocator());
        }

        /// @brief Returns a copy of the set that uses `allocator` and has the same order of iteration.
        ///
        /// Each key is copied with its copy constructor or, if it has none, with its own `copy()`.
        /// `allocator` is not passed to the keys, so keys that are containers keep their own allocators in the copy.
        ///
        /// @param allocator Allocates the memory of the copy. If null, the default allocator is used.
        /// @pre `allocator` outlives the copy, even if the keys are moved to another set.
        [[nodiscard]] HashSet copy(memory::Allocator* allocator) const
            requires CopyableElement<Key>
        {
            HashSet result(allocator);
            result.m_table.copy_from(m_table, [](const StoredEntry& entry) { return StoredEntry{detail::copy_element(entry.key)}; });
            return result;
        }

        [[nodiscard]] std::uint32_t size() const noexcept { return m_table.data().size; }

        [[nodiscard]] bool empty() const noexcept { return size() == 0; }

        /// @brief Returns the number of keys that the set can hold without a new allocation.
        [[nodiscard]] std::uint32_t capacity() const noexcept { return detail::max_hash_table_size(m_table.data().capacity); }

        /// @brief Returns the allocator of the set, or `nullptr` for the default allocator.
        [[nodiscard]] memory::Allocator* allocator() const noexcept { return m_table.data().allocator; }

        /// @brief Finds the key in the set that is equal to `key`.
        ///
        /// @return The key in the set, valid until a key is added or removed, or `nullptr` if there is none.
        [[nodiscard]] const Key* find(Lookup key) const noexcept {
            const StoredEntry* const entry = m_table.find(key);
            return entry != nullptr ? &entry->key : nullptr;
        }

        [[nodiscard]] bool contains(Lookup key) const noexcept { return m_table.find(key) != nullptr; }

        /// @brief Adds a copy of `key`, or does nothing if the key is already in the set.
        ///
        /// @return `false` if the key is already in the set.
        /// @note Invalidates: pointers, references and iterators to all keys, if the key is added.
        bool insert(Lookup key) {
            return m_table.find_or_add(key, [&] { return StoredEntry{detail::make_key<Key, Hash>(key, allocator())}; }).inserted;
        }

        /// @brief Moves `key` to the set, or does nothing if the key is already in the set.
        ///
        /// @return `false` if the key is already in the set. The set and `key` are then unchanged, so `key` can still be used.
        /// @note Invalidates: pointers, references and iterators to all keys, if the key is added.
        bool insert(Key&& key)
            requires(!std::is_trivially_copyable_v<Key>)
        {
            return m_table.find_or_add(static_cast<Lookup>(key), [&] { return StoredEntry{std::move(key)}; }).inserted;
        }

        /// @brief Removes a key.
        ///
        /// @return `false` if the key is not in the set.
        /// @note Invalidates: pointers, references and iterators to all keys, if the key is removed.
        bool erase(Lookup key) noexcept { return m_table.erase(key); }

        /// @brief Removes every key for which `predicate(key)` returns `true`.
        ///
        /// @param predicate Called once for each key, with a `const Key&`. It must not add or remove keys.
        /// @return The number of keys removed.
        /// @note Invalidates: pointers, references and iterators to all keys, if a key is removed.
        template<typename Predicate>
        std::uint32_t erase_if(Predicate predicate) {
            return m_table.erase_if([&](const StoredEntry& entry) -> bool { return predicate(entry.key); });
        }

        /// @brief Removes all keys but keeps the capacity.
        void clear() noexcept { m_table.clear(); }

        /// @brief Removes all keys and frees the memory.
        ///
        /// Unlike `clear()`, does not keep the capacity. The set keeps its allocator and can be used again.
        void reset() noexcept { m_table.reset(); }

        /// @brief Makes room for at least `size` keys in total.
        ///
        /// Does nothing if the set already has that capacity.
        /// Until the set has more than `size` keys, adding one does not allocate memory for the set.
        /// Keys that own memory, such as `String`, still allocate their own.
        ///
        /// @note Invalidates: pointers, references and iterators to all keys, if the capacity changes.
        void reserve(std::uint32_t size) { m_table.reserve(size); }

        /// @brief Makes room for at least `size` keys like `reserve()`, but returns `false` on failure instead of calling `fail()`.
        ///
        /// @return `false` if the allocation fails. The set is then unchanged.
        /// @note Invalidates: pointers, references and iterators to all keys, if the capacity changes.
        [[nodiscard]] bool try_reserve(std::uint32_t size) noexcept { return m_table.try_reserve(size); }

        [[nodiscard]] ConstIterator begin() const noexcept { return m_table.template begin<const Key&>(); }

        [[nodiscard]] ConstIterator end() const noexcept { return m_table.template end<const Key&>(); }

    private:
        Table m_table;
    };

    template<typename Key, typename Hash>
    struct is_trivially_relocatable<HashSet<Key, Hash>> : std::true_type {};

    template<typename Key, typename Hash>
    struct is_zero_constructible<HashSet<Key, Hash>> : std::true_type {};
}
