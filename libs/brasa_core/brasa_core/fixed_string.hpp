#pragma once

#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/failure.hpp>
#include <brasa_core/memory/detail/bytes.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/text/detail/text.hpp>

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace brasa {
    /// @brief Holds UTF-8 text inside the object, without allocating memory.
    ///
    /// `Bytes` is the size of the whole object, not of the text. The object also stores the size of the text and a null terminator,
    /// so the text can have up to `Bytes - 3` bytes, which is the value of `capacity()`.
    ///
    /// Sizes and offsets are in bytes, not code points. The text is not validated.
    /// To search the text or take a part of it, use the functions of `StringView` on `view()`.
    ///
    /// A default-constructed `FixedString` is empty, and so is one whose bytes are all zero.
    /// `FixedString` is trivially copyable, so a struct that contains one can be trivially copyable too.
    ///
    /// If a text does not fit, the constructors, `assign()` and `append()` report `FailureKind::Precondition` through `fail()`,
    /// which does not return. This is checked in every build, including when `NDEBUG` is defined.
    /// In a constant expression, it is a compilation error.
    /// `try_assign()` and `try_append()` return `false` instead, and `assign_truncated()` cuts the text.
    ///
    /// The text passed to a function can be a part of the object itself, as in `text.append(text)`.
    ///
    /// The bytes after the text are always zero.
    /// Comparing the bytes of two `FixedString` objects of the same size therefore compares their texts.
    template<std::uint32_t Bytes>
    class FixedString {
        static_assert(Bytes >= 4 && Bytes <= 65536, "the size of a fixed string must be from 4 to 65536 bytes");
        static_assert(Bytes % 2 == 0, "the size of a fixed string must be even");

    public:
        constexpr FixedString() noexcept = default;

        /// @pre `text` has at most `capacity()` bytes.
        constexpr FixedString(StringView text) noexcept { assign(text); }

        /// @brief Copies the text up to its null terminator.
        ///
        /// @pre `null_terminated` is not null, has a terminator, and its text has at most `capacity()` bytes.
        constexpr FixedString(const char* null_terminated) noexcept
            : FixedString(StringView(null_terminated)) {}

        FixedString(std::nullptr_t) = delete;

        /// @brief Returns the maximum size of the text in bytes, without the null terminator.
        [[nodiscard]] static constexpr std::uint32_t capacity() noexcept { return Bytes - 3; }

        /// @brief Returns the text with a null terminator.
        ///
        /// If the text contains null characters, a function that expects a C string stops at the first one.
        ///
        /// @return A pointer into the object, valid for as long as the object is.
        [[nodiscard]] constexpr const char* c_str() const noexcept { return m_text; }

        [[nodiscard]] constexpr const char* data() const noexcept { return m_text; }

        /// @brief Returns the size of the text in bytes, without the null terminator.
        [[nodiscard]] constexpr std::uint32_t size() const noexcept { return m_size; }

        [[nodiscard]] constexpr bool empty() const noexcept { return m_size == 0; }

        /// @pre `index` is less than `size()`.
        [[nodiscard]] constexpr char operator[](std::uint32_t index) const noexcept {
            BRASA_PRECONDITION(index < m_size, "string index out of range");
            return m_text[index];
        }

        [[nodiscard]] constexpr const char* begin() const noexcept { return m_text; }

        [[nodiscard]] constexpr const char* end() const noexcept { return m_text + m_size; }

        /// @brief Returns a view of the text, valid until the text changes or the object is destroyed.
        [[nodiscard]] constexpr StringView view() const noexcept { return StringView(m_text, m_size); }

        /// @brief Replaces the text with a copy of `text`.
        ///
        /// @pre `text` has at most `capacity()` bytes.
        constexpr void assign(StringView text) noexcept {
            if (!try_assign(text))
                detail::fail_full_string();
        }

        /// @brief Replaces the text like `assign()`, but returns `false` on failure instead of calling `fail()`.
        ///
        /// @return `false` if `text` does not fit. The object is then unchanged.
        [[nodiscard]] constexpr bool try_assign(StringView text) noexcept {
            if (text.size() > capacity())
                return false;

            write(0, text);
            return true;
        }

        /// @brief Replaces the text with a copy of `text`, cut at the end if it does not fit.
        ///
        /// The cut never splits a code point. If only a part of a code point would fit, the whole code point is left out.
        /// If `text` is not valid UTF-8, the cut can be at any byte.
        constexpr void assign_truncated(StringView text) noexcept { write(0, text.substr(0, size_that_fits(text))); }

        /// @brief Adds a copy of `text` at the end.
        ///
        /// @pre `size() + text.size()` is at most `capacity()`.
        constexpr FixedString& append(StringView text) noexcept {
            if (!try_append(text))
                detail::fail_full_string();

            return *this;
        }

        /// @brief Adds a copy of `text` at the end like `append()`, but returns `false` on failure instead of calling `fail()`.
        ///
        /// @return `false` if `text` does not fit after the current text. The object is then unchanged.
        [[nodiscard]] constexpr bool try_append(StringView text) noexcept {
            if (text.size() > capacity() - m_size)
                return false;

            write(m_size, text);
            return true;
        }

        constexpr void clear() noexcept { write(0, StringView()); }

    private:
        static constexpr std::uint32_t size_that_fits(StringView text) noexcept {
            if (text.size() <= capacity())
                return text.size();

            // A code point has at most four bytes, so in valid UTF-8 one of these four positions is the start of a code point.
            for (std::uint32_t size = capacity(), step = 0; step < 4 && size > 0; --size, ++step) {
                if ((static_cast<unsigned char>(text[size]) & 0xC0) != 0x80)
                    return size;
            }

            // With a capacity of 3 or less, the first code point can be the one that does not fit. Otherwise, the text is not valid UTF-8.
            return capacity() > 3 ? capacity() : 0;
        }

        // Replaces everything from `offset` on with `text`, and fills the rest of `m_text` with zeros.
        constexpr void write(std::uint32_t offset, StringView text) noexcept {
            const std::uint32_t size = offset + text.size();
            if (std::is_constant_evaluated()) {
                for (std::uint32_t index = 0; index < text.size(); ++index)
                    m_text[offset + index] = text[index];

                for (std::uint32_t index = size; index < sizeof(m_text); ++index)
                    m_text[index] = '\0';
            } else {
                detail::move_bytes(m_text + offset, text.data(), text.size());
                detail::zero_bytes(m_text + size, sizeof(m_text) - size);
            }

            m_size = static_cast<std::uint16_t>(size);
        }

        std::uint16_t m_size = 0;
        char m_text[Bytes - 2] = {};
    };

    using FixedString32 = FixedString<32>;
    using FixedString64 = FixedString<64>;
    using FixedString128 = FixedString<128>;
    using FixedString512 = FixedString<512>;

    template<std::uint32_t Bytes>
    struct is_zero_constructible<FixedString<Bytes>> : std::true_type {};

    namespace detail {
        template<std::uint32_t Bytes>
        inline constexpr bool IS_OWNED_TEXT<FixedString<Bytes>> = true;
    }
}
