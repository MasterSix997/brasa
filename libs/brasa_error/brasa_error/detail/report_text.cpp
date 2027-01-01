#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/detail/error_view.hpp>

#include <charconv>
#include <cstdint>

namespace brasa::err {
    namespace {
        void append_number(String& out, std::uint64_t value) {
            char buffer[24];
            const auto converted = std::to_chars(buffer, buffer + sizeof(buffer), value);
            out.append(StringView(buffer, static_cast<std::uint32_t>(converted.ptr - buffer)));
        }

        void append_line(String& out, std::uint32_t indent) {
            out += '\n';
            out.resize(out.size() + indent, ' ');
        }

        void append_error(String& out, const ErrorView& error, std::uint32_t indent) {
            out += error.domain_name();
            out += "::";
            if (const StringView name = error.code_name(); !name.empty()) {
                out += name;
            } else {
                out += '#';
                append_number(out, error.code());
            }
            if (const StringView text = error.message(); !text.empty()) {
                out += ": ";
                out += text;
            }

            for (const ErrorField& field : error.fields()) {
                append_line(out, indent + 2);
                out += field.key;
                out += ": ";
                out += field.value;
            }

            const Origin origin = error.origin();
            if (origin.line != 0) {
                append_line(out, indent + 2);
                out += "at ";
                const StringView function = origin.function ? origin.function : "";
                if (!function.empty()) {
                    out += function;
                    out += " (";
                }
                out += origin.file ? origin.file : "";
                out += ':';
                append_number(out, origin.line);
                if (!function.empty()) {
                    out += ')';
                }
            }

            if (const auto cause = error.cause()) {
                append_line(out, indent + 2);
                out += "caused by ";
                append_error(out, *cause, indent + 2);
            }
        }
    }

    String describe(ErrorView error) {
        String out;
        append_error(out, error, 0);
        return out;
    }
}
