#include <brasa_core/string.hpp>

#include <brasa_core/c/string.h>
#include <brasa_core/c/string_view.h>
#include <brasa_core/c/vector.h>
#include <brasa_core/container/detail/vector_buffer.hpp>
#include <brasa_core/failure.hpp>
#include <brasa_core/memory/detail/bytes.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/text/detail/text.hpp>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>

namespace brasa {
    namespace {
        constexpr detail::ElementLayout BYTE_LAYOUT = detail::ELEMENT_LAYOUT<char>;

        enum class Growth : std::uint8_t {
            Exact,
            WithExtraRoom
        };

        // `required` includes the null terminator.
        bool make_room(brasa_string_t& string, std::uint64_t required, Growth growth) noexcept {
            if (required <= string.capacity)
                return true;

            brasa_vector_t buffer = {.data = string.data, .count = string.size, .capacity = string.capacity, .allocator = string.allocator};
            const bool resized = growth == Growth::Exact ? detail::try_reserve_buffer(buffer, required, BYTE_LAYOUT)
                                                         : detail::try_grow_buffer(buffer, required, buffer.capacity, BYTE_LAYOUT);
            if (!resized)
                return false;

            string.data = static_cast<char*>(buffer.data);
            string.capacity = buffer.capacity;
            string.data[string.size] = '\0';
            return true;
        }

        void set_size(brasa_string_t& string, std::uint32_t size) noexcept {
            string.size = size;
            if (string.data != nullptr)
                string.data[size] = '\0';
        }

        bool is_part_of(const brasa_string_t& string, StringView text) noexcept {
            constexpr std::less<> before;
            return string.data != nullptr && !before(text.data(), string.data) && before(text.data(), string.data + string.size);
        }

        bool insert_text(brasa_string_t& string, std::uint32_t offset, StringView text) noexcept {
            if (text.empty())
                return true;

            // If `text` is a part of the string, its pointer is not valid after the block moves. Its position is.
            const bool is_part = is_part_of(string, text);
            const std::ptrdiff_t position = is_part ? text.data() - string.data : 0;
            const std::uint32_t old_size = string.size;
            if (!make_room(string, std::uint64_t{old_size} + text.size() + 1, Growth::WithExtraRoom))
                return false;

            char* const gap = string.data + offset;
            char* const old_end = string.data + old_size;
            if (is_part) {
                // Opening the gap first could move only a part of the text being copied, so the copy goes to the end and is then rotated.
                std::memcpy(old_end, string.data + position, text.size());
                std::rotate(gap, old_end, old_end + text.size());
            } else {
                std::memmove(gap + text.size(), gap, old_size - offset);
                std::memcpy(gap, text.data(), text.size());
            }

            set_size(string, old_size + text.size());
            return true;
        }

        bool assign_text(brasa_string_t& string, StringView text) noexcept {
            // If `text` is a part of the string, it always fits, so the block does not move before the bytes are copied.
            if (!text.empty() && !make_room(string, std::uint64_t{text.size()} + 1, Growth::Exact))
                return false;

            detail::move_bytes(string.data, text.data(), text.size());
            set_size(string, text.size());
            return true;
        }

        void check_memory(bool succeeded, std::uint64_t size) noexcept {
            if (!succeeded)
                fail(
                    {.kind = FailureKind::OutOfMemory,
                        .message = "string cannot grow",
                        .size = static_cast<std::size_t>(size) + 1,
                        .alignment = 1}
                );
        }
    }

    void detail::fail_full_string() noexcept {
        fail({.kind = FailureKind::Precondition, .message = "text too large for a fixed string"});
    }

    void String::reserve(std::uint32_t size) {
        check_memory(try_reserve(size), size);
    }

    void String::resize(std::uint32_t size, char fill) {
        const std::uint32_t old_size = m_raw.size;
        if (size > old_size) {
            check_memory(make_room(m_raw, std::uint64_t{size} + 1, Growth::WithExtraRoom), size);
            std::memset(m_raw.data + old_size, static_cast<unsigned char>(fill), size - old_size);
        }

        set_size(m_raw, size);
    }

    void String::assign(StringView text) {
        check_memory(try_assign(text), text.size());
    }

    bool String::try_assign(StringView text) noexcept {
        return assign_text(m_raw, text);
    }

    String& String::append(StringView text) {
        check_memory(try_append(text), std::uint64_t{m_raw.size} + text.size());
        return *this;
    }

    bool String::try_append(StringView text) noexcept {
        return insert_text(m_raw, m_raw.size, text);
    }

    String& String::append_code_point(char32_t code_point) {
        char bytes[4];
        const std::uint32_t size = utf8_encode(code_point, bytes);
        // The literal is U+FFFD in UTF-8.
        return append(size != 0 ? StringView(bytes, size) : StringView("\xEF\xBF\xBD"));
    }

    void String::insert(std::uint32_t offset, StringView text) {
        BRASA_PRECONDITION(offset <= m_raw.size, "string offset out of range");
        check_memory(insert_text(m_raw, offset, text), std::uint64_t{m_raw.size} + text.size());
    }

    void String::erase(std::uint32_t offset, std::uint32_t count) noexcept {
        BRASA_PRECONDITION(offset <= m_raw.size, "string offset out of range");
        const std::uint32_t removed = std::min(count, m_raw.size - offset);
        if (removed == 0)
            return;

        char* const first = m_raw.data + offset;
        std::memmove(first, first + removed, m_raw.size - offset - removed);
        set_size(m_raw, m_raw.size - removed);
    }
}

bool brasa_string_assign(brasa_string_t* string, brasa_string_view_t text) {
    return brasa::assign_text(*string, std::bit_cast<brasa::StringView>(text));
}

bool brasa_string_append(brasa_string_t* string, brasa_string_view_t text) {
    return brasa::insert_text(*string, string->size, std::bit_cast<brasa::StringView>(text));
}

bool brasa_string_reserve(brasa_string_t* string, uint32_t size) {
    return brasa::make_room(*string, std::uint64_t{size} + (size != 0 ? 1 : 0), brasa::Growth::Exact);
}

void brasa_string_clear(brasa_string_t* string) {
    brasa::set_size(*string, 0);
}

void brasa_string_reset(brasa_string_t* string) {
    brasa_vector_t buffer = {.data = string->data, .count = 0, .capacity = string->capacity, .allocator = string->allocator};
    if (buffer.data != nullptr)
        brasa::detail::free_buffer(buffer, brasa::BYTE_LAYOUT);

    *string = {.data = nullptr, .size = 0, .capacity = 0, .allocator = string->allocator};
}

const char* brasa_string_c_str(const brasa_string_t* string) {
    return string->data != nullptr ? string->data : "";
}
