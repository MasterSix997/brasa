#include <brasa_error/detail/error_view.hpp>

#include <charconv>
#include <cstddef>
#include <string>

namespace brasa::err {
    namespace {
        void append_number(std::string& out, std::uint64_t value) {
            char buffer[24];
            const auto converted = std::to_chars(buffer, buffer + sizeof(buffer), value);
            out.append(buffer, converted.ptr);
        }

        void append_line(std::string& out, std::size_t indent) {
            out += '\n';
            out.append(indent, ' ');
        }

        void append_error(std::string& out, const ErrorView& error, std::size_t indent) {
            out += error.domain_name();
            out += "::";
            if (const std::string_view name = error.code_name(); !name.empty()) {
                out += name;
            } else {
                out += '#';
                append_number(out, error.code());
            }
            if (const std::string_view text = error.message(); !text.empty()) {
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
                const std::string_view function = origin.function ? origin.function : "";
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

    std::string describe(ErrorView error) {
        std::string out;
        append_error(out, error, 0);
        return out;
    }
}
