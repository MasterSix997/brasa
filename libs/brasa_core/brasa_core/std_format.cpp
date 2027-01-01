#include <brasa_core/std_format.hpp>

#include <brasa_core/string.hpp>

#include <cstddef>
#include <format>
#include <iterator>
#include <string_view>

namespace brasa {
    namespace {
        // Adds each character written by `std::vformat_to()` at the end of a `String`.
        // `std::back_inserter()` requires a `push_back()` function, which `String` does not have.
        class StringAppender {
        public:
            using iterator_category = std::output_iterator_tag;
            using value_type = void;
            using difference_type = std::ptrdiff_t;
            using pointer = void;
            using reference = void;

            explicit StringAppender(String& text) noexcept
                : m_text(&text) {}

            StringAppender& operator=(char character) {
                m_text->append(character);
                return *this;
            }

            StringAppender& operator*() noexcept { return *this; }

            StringAppender& operator++() noexcept { return *this; }

            StringAppender operator++(int) noexcept { return *this; }

        private:
            String* m_text;
        };
    }

    String detail::format_text(std::string_view format, std::format_args args) {
        String text;
        std::vformat_to(StringAppender(text), format, args);
        return text;
    }
}
