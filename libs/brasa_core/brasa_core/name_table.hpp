#pragma once

#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/export.h>
#include <brasa_core/hash_map.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/name.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/type/relocatable.hpp>

#include <cstdint>
#include <type_traits>

namespace brasa {
    /// @brief Tells what `NameTable::insert()` did with a text.
    enum class NameStatus : std::uint8_t {
        Inserted,
        /// The table already had this text.
        Existing,
        /// The table has another text with the same hash. The new text was not added.
        Collision
    };

    /// @brief Stores the texts of names, because a `Name` has only the hash.
    ///
    /// The table owns a copy of each text. Adding the same text again does not store another copy, and a single `erase()` removes it.
    ///
    /// Memory is allocated only when texts are added.
    /// If an allocation fails, the table reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
    class NameTable {
    public:
        /// @brief Holds the name of a text and what `insert()` did with the text.
        struct Added {
            Name name;
            NameStatus status;
        };

        NameTable() noexcept = default;

        /// @brief Creates an empty table that uses `allocator`.
        ///
        /// Does not allocate memory.
        ///
        /// @param allocator Allocates the memory of the table and of the texts. If null, the default allocator is used.
        /// @pre `allocator` outlives the table, even if the texts are moved to another table.
        explicit NameTable(memory::Allocator* allocator) noexcept
            : m_texts(allocator) {}

        /// @brief Adds a copy of `text`, unless the table already has it.
        ///
        /// @param text The text to add. An empty text means no name and is not stored.
        /// @return The name of `text` and what was done with it. For an empty text, an empty `Name` and `NameStatus::Existing`.
        /// After a `NameStatus::Collision`, `find()` with this name returns the text that was already in the table, not `text`.
        BRASA_CORE_API Added insert(StringView text);

        /// @brief Returns the text of `name`.
        ///
        /// @return The text, or an empty view if the table does not have it.
        /// The text has a null terminator and stays valid until it is removed from the table, even if others are added.
        [[nodiscard]] BRASA_CORE_API StringView find(Name name) const noexcept;

        /// @brief Removes the text of `name`.
        ///
        /// @return `false` if the table does not have it.
        /// @note Invalidates: the view of this text returned by `find()`.
        BRASA_CORE_API bool erase(Name name) noexcept;

        /// @brief Removes all texts.
        ///
        /// @note Invalidates: every view returned by `find()`.
        BRASA_CORE_API void clear() noexcept;

        /// @brief Returns the number of texts.
        [[nodiscard]] std::uint32_t size() const noexcept { return m_texts.size(); }

    private:
        HashMap<Name, String> m_texts;
    };

    template<>
    struct is_trivially_relocatable<NameTable> : std::true_type {};

    template<>
    struct is_zero_constructible<NameTable> : std::true_type {};
}
