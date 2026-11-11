#include <brasa_error/detail/error.hpp>

#include <charconv>

namespace brasa::err::detail {
    namespace {
        template<typename T>
        std::string number_text(T value) {
            char buffer[64];
            const auto converted = std::to_chars(buffer, buffer + sizeof(buffer), value);
            return std::string(buffer, converted.ptr);
        }
    }

    std::string field_text(std::int64_t value) { return number_text(value); }

    std::string field_text(std::uint64_t value) { return number_text(value); }

    std::string field_text(float value) { return number_text(value); }

    std::string field_text(double value) { return number_text(value); }

    std::string field_text(long double value) { return number_text(value); }
}
