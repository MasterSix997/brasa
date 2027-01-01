#pragma once

#include <brasa_core/c/string.h>
#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/export.h>
#include <brasa_core/failure.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/text/detail/text.hpp>
#include <brasa_core/type/relocatable.hpp>

#include <cstdint>
#include <type_traits>
#include <utility>

namespace brasa {
    /// @brief Holds UTF-8 text in a block of memory that grows as needed.
    ///
    /// Sizes and offsets are in bytes, not code points. The text is not validated.
    /// To search the text or take a part of it, use the functions of `StringView` on `view()`.
    ///
    /// A default-constructed `String` is empty and uses the default allocator, and so does one whose bytes are all zero.
    /// Memory is allocated only when text is added or `reserve()` is called. Even a short text needs an allocation.
    /// If the maximum size of the text is known, `FixedString` stores it without allocating.
    ///
    /// Copies are explicit, through `copy()`. Creating a `String` from a text is also explicit, as in `String name("abc")`.
    /// Moving a `String` transfers its block and allocator. The source is left empty, keeps its allocator and can be used again.
    ///
    /// If an allocation fails, the string reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
    /// `try_reserve()`, `try_assign()` and `try_append()` return `false` instead.
    ///
    /// The text passed to a function can be a part of the string itself, as in `string.append(string.view())`.
    ///
    /// `String` has the same layout as `brasa_string_t`. `raw()` and `from_raw()` convert between them without copying.
    class String {
    public:
        constexpr String() noexcept = default;

        /// @brief Creates an empty string that uses `allocator`.
        ///
        /// Does not allocate memory.
        ///
        /// @param allocator Allocates the memory of the text. If null, the default allocator is used.
        /// @pre `allocator` outlives the string, even if the text is moved to another string.
        explicit String(memory::Allocator* allocator) noexcept
            : m_raw{.data = nullptr, .size = 0, .capacity = 0, .allocator = allocator != nullptr ? allocator->c() : nullptr} {}

        /// @brief Creates a string with a copy of `text`.
        ///
        /// @param text The text to copy.
        /// @param allocator Allocates the memory of the text. If null, the default allocator is used.
        /// @pre `allocator` outlives the string, even if the text is moved to another string.
        explicit String(StringView text, memory::Allocator* allocator = nullptr)
            : String(allocator) {
            assign(text);
        }

        String(const String&) = delete;
        String& operator=(const String&) = delete;

        String(String&& other) noexcept
            : m_raw(other.m_raw) {
            other.m_raw = {.data = nullptr, .size = 0, .capacity = 0, .allocator = other.m_raw.allocator};
        }

        String& operator=(String&& other) noexcept {
            String taken(std::move(other));
            std::swap(m_raw, taken.m_raw);
            return *this;
        }

        ~String() {
            if (m_raw.data != nullptr)
                reset();
        }

        /// @brief Returns a copy of the string that uses the same allocator.
        [[nodiscard]] String copy() const { return copy(allocator()); }

        /// @brief Returns a copy of the string that uses `allocator`.
        ///
        /// @param allocator Allocates the memory of the copy. If null, the default allocator is used.
        /// @pre `allocator` outlives the copy, even if the text is moved to another string.
        [[nodiscard]] String copy(memory::Allocator* allocator) const { return String(view(), allocator); }

        /// @brief Returns the text with a null terminator.
        ///
        /// If the text contains null characters, a function that expects a C string stops at the first one.
        ///
        /// @return The text, valid until the string changes. Never null, even if nothing was allocated.
        [[nodiscard]] const char* c_str() const noexcept { return m_raw.data != nullptr ? m_raw.data : ""; }

        /// @brief Returns a pointer to the text, or null if nothing was allocated.
        ///
        /// Unlike this pointer, the one returned by `c_str()` is never null.
        [[nodiscard]] char* data() noexcept { return m_raw.data; }

        /// @brief Returns a pointer to the text, or null if nothing was allocated.
        ///
        /// Unlike this pointer, the one returned by `c_str()` is never null.
        [[nodiscard]] const char* data() const noexcept { return m_raw.data; }

        /// @brief Returns the size of the text in bytes, without the null terminator.
        [[nodiscard]] std::uint32_t size() const noexcept { return m_raw.size; }

        /// @brief Returns the maximum size that the text can have without a new allocation, in bytes and without the null terminator.
        [[nodiscard]] std::uint32_t capacity() const noexcept { return m_raw.capacity != 0 ? m_raw.capacity - 1 : 0; }

        [[nodiscard]] bool empty() const noexcept { return m_raw.size == 0; }

        /// @pre `index` is less than `size()`.
        [[nodiscard]] char& operator[](std::uint32_t index) noexcept {
            BRASA_PRECONDITION(index < m_raw.size, "string index out of range");
            return m_raw.data[index];
        }

        /// @pre `index` is less than `size()`.
        [[nodiscard]] char operator[](std::uint32_t index) const noexcept {
            BRASA_PRECONDITION(index < m_raw.size, "string index out of range");
            return m_raw.data[index];
        }

        [[nodiscard]] char* begin() noexcept { return m_raw.data; }

        [[nodiscard]] const char* begin() const noexcept { return m_raw.data; }

        [[nodiscard]] char* end() noexcept { return m_raw.data + m_raw.size; }

        [[nodiscard]] const char* end() const noexcept { return m_raw.data + m_raw.size; }

        /// @brief Returns a view of the text, valid until the string changes.
        [[nodiscard]] StringView view() const noexcept { return StringView(m_raw.data, m_raw.size); }

        /// @brief Returns the allocator of the string, or `nullptr` for the default allocator.
        [[nodiscard]] memory::Allocator* allocator() const noexcept { return memory::Allocator::from_c(m_raw.allocator); }

        /// @brief Makes room for a text of at least `size` bytes in total, without counting the null terminator.
        ///
        /// Does nothing if the string already has that room. Otherwise, the new capacity is exactly `size`, with no extra room.
        /// Calling it before every `append()` therefore causes more reallocations than letting the string grow by itself.
        ///
        /// @note Invalidates: pointers to the text, if the capacity changes.
        BRASA_CORE_API void reserve(std::uint32_t size);

        /// @brief Makes room for `size` bytes of text like `reserve()`, but returns `false` on failure instead of calling `fail()`.
        ///
        /// @return `false` if the allocation fails. The string is then unchanged.
        /// @note Invalidates: pointers to the text, if the capacity changes.
        [[nodiscard]] bool try_reserve(std::uint32_t size) noexcept { return brasa_string_reserve(&m_raw, size); }

        /// @brief Changes the size of the text by removing bytes from the end or adding copies of `fill`.
        ///
        /// Never reduces the capacity.
        ///
        /// @param size New size of the text, in bytes, without the null terminator.
        /// @param fill Byte written to each new position. If omitted, the new positions are filled with null characters.
        /// @note Invalidates: pointers to the text, if the capacity changes.
        BRASA_CORE_API void resize(std::uint32_t size, char fill = '\0');

        /// @brief Removes the text but keeps the capacity.
        void clear() noexcept { brasa_string_clear(&m_raw); }

        /// @brief Removes the text and frees the memory.
        ///
        /// Unlike `clear()`, does not keep the capacity. The string keeps its allocator and can be used again.
        void reset() noexcept { brasa_string_reset(&m_raw); }

        /// @brief Replaces the text with a copy of `text`.
        ///
        /// @note Invalidates: pointers to the text.
        BRASA_CORE_API void assign(StringView text);

        /// @brief Replaces the text like `assign()`, but returns `false` on failure instead of calling `fail()`.
        ///
        /// @return `false` if the allocation fails. The string is then unchanged.
        /// @note Invalidates: pointers to the text.
        [[nodiscard]] BRASA_CORE_API bool try_assign(StringView text) noexcept;

        /// @brief Adds a copy of `text` at the end.
        ///
        /// @note Invalidates: pointers to the text, if the capacity changes.
        BRASA_CORE_API String& append(StringView text);

        /// @brief Adds a character at the end.
        ///
        /// @param character A single byte. To add a character outside ASCII, use `append_code_point()` or pass its text to `append()`.
        /// @note Invalidates: pointers to the text, if the capacity changes.
        String& append(char character) {
            const std::uint32_t size = m_raw.size;
            // The second byte is the null terminator.
            if (std::uint64_t{size} + 2 > m_raw.capacity)
                return append(StringView(&character, 1));

            m_raw.data[size] = character;
            m_raw.data[size + 1] = '\0';
            m_raw.size = size + 1;
            return *this;
        }

        /// @brief Adds a copy of `text` at the end like `append()`, but returns `false` on failure instead of calling `fail()`.
        ///
        /// @return `false` if the allocation fails. The string is then unchanged.
        /// @note Invalidates: pointers to the text, if the capacity changes.
        [[nodiscard]] BRASA_CORE_API bool try_append(StringView text) noexcept;

        /// @brief Adds a code point at the end, encoded as UTF-8.
        ///
        /// @param code_point The code point to add. If it is a surrogate or is above U+10FFFF, U+FFFD is added instead.
        /// @note Invalidates: pointers to the text, if the capacity changes.
        BRASA_CORE_API String& append_code_point(char32_t code_point);

        /// @brief Adds a copy of `text` at the end, like `append()`.
        ///
        /// @note Invalidates: pointers to the text, if the capacity changes.
        String& operator+=(StringView text) { return append(text); }

        /// @brief Adds a character at the end, like `append()`.
        ///
        /// @param character A single byte. To add a character outside ASCII, use `append_code_point()` or pass its text to `append()`.
        /// @note Invalidates: pointers to the text, if the capacity changes.
        String& operator+=(char character) { return append(character); }

        /// @brief Inserts a copy of `text` at `offset`.
        ///
        /// @param offset Position of the first inserted byte. `size()` adds the text at the end.
        /// @param text The text to copy.
        /// @pre `offset` is at most `size()`.
        /// @note Invalidates: pointers to the text from `offset` on, or to all of it if the capacity changes.
        BRASA_CORE_API void insert(std::uint32_t offset, StringView text);

        /// @brief Removes a part of the text.
        ///
        /// @param offset Position of the first byte to remove.
        /// @param count Maximum number of bytes to remove. If omitted or larger than the rest of the text, removes up to the end.
        /// @pre `offset` is at most `size()`.
        /// @note Invalidates: pointers to the text from `offset` on.
        BRASA_CORE_API void erase(std::uint32_t offset, std::uint32_t count = npos) noexcept;

        /// @brief Returns this string as a `brasa_string_t`, to pass to C code.
        ///
        /// @return A reference to this string, not a copy, valid for as long as the string is.
        [[nodiscard]] brasa_string_t& raw() noexcept { return m_raw; }

        /// @brief Returns this string as a read-only `brasa_string_t`, to pass to C code.
        ///
        /// @return A reference to this string, not a copy, valid for as long as the string is.
        [[nodiscard]] const brasa_string_t& raw() const noexcept { return m_raw; }

        /// @brief Converts a `brasa_string_t` to a `String` without copying it.
        ///
        /// The destructor of `String` does not run for `raw`.
        /// To free the memory, call `reset()` on the result or move it to another `String`.
        ///
        /// @return A reference to `raw` itself, valid for as long as `raw` is.
        [[nodiscard]] static String& from_raw(brasa_string_t& raw) noexcept {
            // SAFETY: `String` is standard-layout and `m_raw` is its only member, so both types have the same address and layout.
            return reinterpret_cast<String&>(raw);
        }

    private:
        brasa_string_t m_raw = {};
    };

    template<>
    struct is_trivially_relocatable<String> : std::true_type {};

    template<>
    struct is_zero_constructible<String> : std::true_type {};

    namespace detail {
        template<>
        inline constexpr bool IS_OWNED_TEXT<String> = true;
    }
}
