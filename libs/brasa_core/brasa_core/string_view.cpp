#include <brasa_core/string_view.hpp>

#include <brasa_core/failure.hpp>

#include <cstdint>
#include <cstring>

namespace brasa {
    namespace {
        constexpr char32_t REPLACEMENT_CHARACTER = 0xFFFD;

        // The first byte of a sequence gives its length and the range of the second byte.
        // After some first bytes, the second byte has a narrower range, which rejects overlong forms, surrogates and values above U+10FFFF.
        // A `size` of zero means that no sequence starts with that byte.
        struct SequenceStart {
            std::uint32_t size;
            std::uint8_t second_min;
            std::uint8_t second_max;
        };

        SequenceStart sequence_start(std::uint8_t first) noexcept {
            if (first < 0x80)
                return {.size = 1, .second_min = 0, .second_max = 0};

            if (first >= 0xC2 && first <= 0xDF)
                return {.size = 2, .second_min = 0x80, .second_max = 0xBF};

            if (first >= 0xE0 && first <= 0xEF) {
                const std::uint8_t second_min = first == 0xE0 ? 0xA0 : 0x80;
                const std::uint8_t second_max = first == 0xED ? 0x9F : 0xBF;
                return {.size = 3, .second_min = second_min, .second_max = second_max};
            }

            if (first >= 0xF0 && first <= 0xF4) {
                const std::uint8_t second_min = first == 0xF0 ? 0x90 : 0x80;
                const std::uint8_t second_max = first == 0xF4 ? 0x8F : 0xBF;
                return {.size = 4, .second_min = second_min, .second_max = second_max};
            }

            return {.size = 0, .second_min = 0, .second_max = 0};
        }

        std::uint8_t byte_at(StringView text, std::uint32_t index) noexcept {
            return static_cast<std::uint8_t>(text[index]);
        }
    }

    std::uint32_t detail::find_byte(const char* data, std::uint32_t size, char character) noexcept {
        const void* found = std::memchr(data, static_cast<unsigned char>(character), size);
        return found != nullptr ? static_cast<std::uint32_t>(static_cast<const char*>(found) - data) : npos;
    }

    bool ascii_equal_ignore_case(StringView left, StringView right) noexcept {
        if (left.size() != right.size())
            return false;

        for (std::uint32_t index = 0; index < left.size(); ++index) {
            if (ascii_lower(left[index]) != ascii_lower(right[index]))
                return false;
        }

        return true;
    }

    Utf8Decoded utf8_decode(StringView text) noexcept {
        BRASA_PRECONDITION(!text.empty(), "no text to decode");
        const std::uint8_t first = byte_at(text, 0);
        const SequenceStart start = sequence_start(first);
        if (start.size == 1)
            return {.code_point = first, .size = 1, .valid = true};

        if (start.size == 0)
            return {.code_point = REPLACEMENT_CHARACTER, .size = 1, .valid = false};

        // The first byte holds the highest bits of the code point: 5, 4 or 3 bits in a sequence of 2, 3 or 4 bytes.
        char32_t code_point = first & (0x7Fu >> start.size);
        for (std::uint32_t index = 1; index < start.size; ++index) {
            const std::uint8_t minimum = index == 1 ? start.second_min : std::uint8_t{0x80};
            const std::uint8_t maximum = index == 1 ? start.second_max : std::uint8_t{0xBF};
            if (index == text.size() || byte_at(text, index) < minimum || byte_at(text, index) > maximum)
                return {.code_point = REPLACEMENT_CHARACTER, .size = index, .valid = false};

            code_point = (code_point << 6) | (byte_at(text, index) & 0x3Fu);
        }

        return {.code_point = code_point, .size = start.size, .valid = true};
    }

    std::uint32_t utf8_encode(char32_t code_point, char (&bytes)[4]) noexcept {
        const auto tail = [code_point](unsigned shift) { return static_cast<char>(0x80u | ((code_point >> shift) & 0x3Fu)); };
        if (code_point < 0x80) {
            bytes[0] = static_cast<char>(code_point);
            return 1;
        }

        if (code_point < 0x800) {
            bytes[0] = static_cast<char>(0xC0u | (code_point >> 6));
            bytes[1] = tail(0);
            return 2;
        }

        if (code_point < 0x10000) {
            if (code_point >= 0xD800 && code_point <= 0xDFFF)
                return 0;

            bytes[0] = static_cast<char>(0xE0u | (code_point >> 12));
            bytes[1] = tail(6);
            bytes[2] = tail(0);
            return 3;
        }

        if (code_point > 0x10FFFF)
            return 0;

        bytes[0] = static_cast<char>(0xF0u | (code_point >> 18));
        bytes[1] = tail(12);
        bytes[2] = tail(6);
        bytes[3] = tail(0);
        return 4;
    }

    std::uint32_t utf8_count(StringView text) noexcept {
        std::uint32_t count = 0;
        for (; !text.empty(); ++count)
            text = text.substr(utf8_decode(text).size);

        return count;
    }

    bool utf8_valid(StringView text) noexcept {
        while (!text.empty()) {
            const Utf8Decoded decoded = utf8_decode(text);
            if (!decoded.valid)
                return false;

            text = text.substr(decoded.size);
        }

        return true;
    }
}
