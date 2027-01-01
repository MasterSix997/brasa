#include <brasa_core/string.hpp>
#include <brasa_error/detail/error.hpp>

#include <charconv>
#include <cstdint>

namespace brasa::err::detail {
    namespace {
        template<typename T>
        String number_text(T value) {
            char buffer[64];
            const auto converted = std::to_chars(buffer, buffer + sizeof(buffer), value);
            return String(StringView(buffer, static_cast<std::uint32_t>(converted.ptr - buffer)));
        }
    }

    String field_text(std::int64_t value) { return number_text(value); }

    String field_text(std::uint64_t value) { return number_text(value); }

    String field_text(float value) { return number_text(value); }

    String field_text(double value) { return number_text(value); }

    String field_text(long double value) { return number_text(value); }
}
