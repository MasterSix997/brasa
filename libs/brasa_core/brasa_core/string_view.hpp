#pragma once

#include <brasa_core/export.h>
#include <brasa_core/failure.hpp>
#include <brasa_core/span.hpp>

#include <compare>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace brasa {
    class StringView;

    /// @brief Value returned by the search functions of `StringView` when nothing is found.
    inline constexpr std::uint32_t npos = UINT32_MAX;

    namespace detail {
        [[nodiscard]] BRASA_CORE_API std::uint32_t find_byte(const char* data, std::uint32_t size, char character) noexcept;
    }

    /// @brief Refers to UTF-8 text without owning it.
    ///
    /// Sizes and offsets are in bytes, not code points. Use `utf8_count()` to count code points.
    /// The text is not validated. Use `utf8_valid()` to check text that comes from a file, the network or a script.
    ///
    /// String literals, `std::string` and `std::string_view` convert to a `StringView` implicitly.
    /// Copying a `StringView` does not copy the text.
    ///
    /// A default-constructed `StringView` is empty and its `data()` is null. It is equal to `""`.
    /// `StringView` has the same layout as `brasa_string_view_t` and converts to and from it with `std::bit_cast`.
    ///
    /// @pre The text stays valid and at the same address while the `StringView` is used.
    /// @warning The text is not null-terminated in general. Do not pass `data()` to a function that expects a C string.
    /// @warning A `StringView` of a temporary `std::string` is valid only until the end of the full expression.
    /// It can be passed as an argument, but must not be stored.
    class StringView {
    public:
        constexpr StringView() noexcept = default;

        /// @param text The first byte of the text. It does not need a null terminator, and can be null if `size` is zero.
        /// @param size Size of the text, in bytes.
        /// @pre `text` points to at least `size` bytes.
        constexpr StringView(const char* text, std::uint32_t size) noexcept
            : m_data(text)
            , m_size(size) {}

        /// @brief Refers to the text up to its null terminator, which is not included.
        ///
        /// A character array also uses this constructor, so the rest of the array after the first terminator is ignored.
        ///
        /// @pre `null_terminated` is not null, has a terminator, and its text has at most `UINT32_MAX` bytes.
        /// @note Cost: reads the whole text to find its size.
        constexpr StringView(const char* null_terminated) noexcept
            : m_data(null_terminated)
            , m_size(measure(null_terminated)) {}

        /// @brief Refers to the text of a `u8""` literal or another `char8_t` string, up to its null terminator.
        ///
        /// @pre `null_terminated` is not null, has a terminator, and its text has at most `UINT32_MAX` bytes.
        /// @note Cost: reads the whole text to find its size.
        StringView(const char8_t* null_terminated) noexcept
            // SAFETY: `char` can read the bytes of any object.
            : StringView(reinterpret_cast<const char*>(null_terminated)) {}

        StringView(std::nullptr_t) = delete;

        /// @brief Refers to all the text of a string, a view or another container of `char`.
        ///
        /// The size comes from `range.size()`, so null characters inside the text are kept.
        ///
        /// @pre `range` has at most `UINT32_MAX` bytes.
        /// @warning If `range` is a temporary container, the `StringView` is valid only until the end of the full expression.
        template<typename Range>
            requires(!std::is_same_v<Range, StringView> && ContiguousOf<const Range, const char>)
        constexpr StringView(const Range& range) noexcept
            : m_data(range.data())
            , m_size(static_cast<std::uint32_t>(range.size())) {
            BRASA_PRECONDITION(static_cast<std::size_t>(range.size()) <= UINT32_MAX, "text too large for a string view");
        }

        [[nodiscard]] constexpr const char* data() const noexcept { return m_data; }

        [[nodiscard]] constexpr std::uint32_t size() const noexcept { return m_size; }

        [[nodiscard]] constexpr bool empty() const noexcept { return m_size == 0; }

        /// @brief Returns the byte at `index`, which can be only a part of a code point.
        ///
        /// @pre `index` is less than `size()`.
        [[nodiscard]] constexpr char operator[](std::uint32_t index) const noexcept {
            BRASA_PRECONDITION(index < m_size, "string view index out of range");
            return m_data[index];
        }

        [[nodiscard]] constexpr const char* begin() const noexcept { return m_data; }

        [[nodiscard]] constexpr const char* end() const noexcept { return m_data + m_size; }

        /// @brief Returns a part of the text, without copying it.
        ///
        /// The part can start or end in the middle of a code point, because positions are in bytes.
        ///
        /// @param offset Position of the first byte.
        /// @param count Maximum size of the part, in bytes. If omitted or larger than the rest of the text, the part goes to the end.
        /// @pre `offset` is at most `size()`.
        [[nodiscard]] constexpr StringView substr(std::uint32_t offset, std::uint32_t count = npos) const noexcept {
            BRASA_PRECONDITION(offset <= m_size, "string view offset out of range");
            const std::uint32_t available = m_size - offset;
            return StringView(m_data + offset, count < available ? count : available);
        }

        [[nodiscard]] constexpr bool starts_with(StringView prefix) const noexcept {
            return prefix.m_size <= m_size && compare_bytes(m_data, prefix.m_data, prefix.m_size) == 0;
        }

        [[nodiscard]] constexpr bool ends_with(StringView suffix) const noexcept {
            return suffix.m_size <= m_size && compare_bytes(m_data + (m_size - suffix.m_size), suffix.m_data, suffix.m_size) == 0;
        }

        /// @brief Finds the first occurrence of a character at or after `from`.
        ///
        /// @param character A single byte. To find a character outside ASCII, pass its text to the other overload.
        /// @param from Position where the search starts, in bytes. If it is past the end, nothing is found.
        /// @return The position from the start of the whole text, in bytes, or `npos` if the character is not found.
        [[nodiscard]] constexpr std::uint32_t find(char character, std::uint32_t from = 0) const noexcept {
            if (from >= m_size)
                return npos;

            // `detail::find_byte()` cannot run in a constant expression, which uses the loop below.
            if (!std::is_constant_evaluated()) {
                const std::uint32_t position = detail::find_byte(m_data + from, m_size - from, character);
                return position != npos ? from + position : npos;
            }

            for (std::uint32_t index = from; index < m_size; ++index) {
                if (m_data[index] == character)
                    return index;
            }

            return npos;
        }

        /// @brief Finds the first occurrence of a text at or after `from`.
        ///
        /// @param text The text to find. If empty, it is found at `from` itself.
        /// @param from Position where the search starts, in bytes. If it is past the end, nothing is found.
        /// @return The position from the start of the whole text, in bytes, or `npos` if `text` is not found.
        [[nodiscard]] constexpr std::uint32_t find(StringView text, std::uint32_t from = 0) const noexcept {
            if (from > m_size || text.m_size > m_size - from)
                return npos;

            if (text.m_size == 0)
                return from;

            const std::uint32_t last_start = m_size - text.m_size;
            for (std::uint32_t index = find(text.m_data[0], from); index <= last_start; index = find(text.m_data[0], index + 1)) {
                if (compare_bytes(m_data + index, text.m_data, text.m_size) == 0)
                    return index;
            }

            return npos;
        }

        /// @brief Finds the last occurrence of a character.
        ///
        /// @param character A single byte, so only ASCII characters can be found.
        /// @return The position from the start of the text, in bytes, or `npos` if the character is not found.
        [[nodiscard]] constexpr std::uint32_t rfind(char character) const noexcept {
            for (std::uint32_t index = m_size; index > 0; --index) {
                if (m_data[index - 1] == character)
                    return index - 1;
            }

            return npos;
        }

        [[nodiscard]] friend constexpr bool operator==(StringView left, StringView right) noexcept {
            return left.m_size == right.m_size && compare_bytes(left.m_data, right.m_data, left.m_size) == 0;
        }

        /// @brief Compares the texts byte by byte, as unsigned values.
        ///
        /// For valid UTF-8, this is the order of the code points, not the alphabetical order of a language.
        [[nodiscard]] friend constexpr std::strong_ordering operator<=>(StringView left, StringView right) noexcept {
            const std::uint32_t shared = left.m_size < right.m_size ? left.m_size : right.m_size;
            const int order = compare_bytes(left.m_data, right.m_data, shared);
            return order != 0 ? order <=> 0 : left.m_size <=> right.m_size;
        }

    private:
        static constexpr std::uint32_t measure(const char* text) noexcept {
            BRASA_PRECONDITION(text != nullptr, "string view text is null");
            std::size_t size = 0;
            if (std::is_constant_evaluated()) {
                while (text[size] != '\0')
                    ++size;
            } else {
                size = __builtin_strlen(text);
            }

            BRASA_PRECONDITION(size <= UINT32_MAX, "text too large for a string view");
            return static_cast<std::uint32_t>(size);
        }

        // GCC only evaluates `strlen()` and `memcmp()` at compile time for string literals, not for text stored in another object.
        // The loops here and in `measure()` cover that case.
        static constexpr int compare_bytes(const char* left, const char* right, std::uint32_t size) noexcept {
            if (std::is_constant_evaluated()) {
                for (std::uint32_t index = 0; index < size; ++index) {
                    if (left[index] != right[index])
                        return static_cast<unsigned char>(left[index]) < static_cast<unsigned char>(right[index]) ? -1 : 1;
                }

                return 0;
            }

            // An empty view can have a null pointer, which `memcmp()` does not accept even for zero bytes.
            return size != 0 ? __builtin_memcmp(left, right, size) : 0;
        }

        const char* m_data = nullptr;
        std::uint32_t m_size = 0;
    };

    /// @brief Converts an uppercase ASCII letter to lowercase. Any other byte is returned unchanged.
    [[nodiscard]] constexpr char ascii_lower(char character) noexcept {
        return character >= 'A' && character <= 'Z' ? static_cast<char>(character + ('a' - 'A')) : character;
    }

    /// @brief Compares two texts, ignoring the difference between uppercase and lowercase ASCII letters.
    ///
    /// Characters outside ASCII are equal only if their bytes are the same.
    [[nodiscard]] BRASA_CORE_API bool ascii_equal_ignore_case(StringView left, StringView right) noexcept;

    /// @brief Holds the result of `utf8_decode()`.
    ///
    /// `size` is the number of bytes to advance to reach the next code point.
    /// `utf8_decode()` never sets it to zero, so a loop that advances by `size` always ends.
    ///
    /// If `valid` is `false`, the bytes are not valid UTF-8, `code_point` is U+FFFD and `size` is the number of invalid bytes to skip.
    /// Check `valid` to detect an error, because valid text can also contain U+FFFD.
    struct Utf8Decoded {
        char32_t code_point = 0;
        std::uint32_t size = 0;
        bool valid = false;
    };

    /// @brief Decodes the first code point of a text.
    ///
    /// To decode the whole text, call it again with `text.substr(decoded.size)` until the text is empty.
    ///
    /// @return The code point and its size in bytes. If the text starts with an invalid or incomplete sequence, `valid` is `false`,
    /// `code_point` is U+FFFD and `size` is the number of bytes to skip, from 1 to 3.
    /// @pre `text` is not empty.
    [[nodiscard]] BRASA_CORE_API Utf8Decoded utf8_decode(StringView text) noexcept;

    /// @brief Encodes a code point as UTF-8.
    ///
    /// @param code_point The code point to encode.
    /// @param bytes Receives the encoded bytes, without a null terminator. Unchanged if the code point cannot be encoded.
    /// @return The number of bytes written, from 1 to 4, or zero if `code_point` is a surrogate or is above U+10FFFF.
    [[nodiscard]] BRASA_CORE_API std::uint32_t utf8_encode(char32_t code_point, char (&bytes)[4]) noexcept;

    /// @brief Counts the code points of a text.
    ///
    /// The result can differ from the number of visible characters, because one character can use several code points.
    /// In invalid text, each sequence that `utf8_decode()` skips counts as one.
    [[nodiscard]] BRASA_CORE_API std::uint32_t utf8_count(StringView text) noexcept;

    /// @brief Checks whether the whole text is valid UTF-8. An empty text is valid.
    [[nodiscard]] BRASA_CORE_API bool utf8_valid(StringView text) noexcept;
}
