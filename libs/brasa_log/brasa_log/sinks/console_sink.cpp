#include "console_sink.hpp"
#include <brasa_core/span.hpp>
#include <brasa_core/std_format.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/vector.hpp>
#include <brasa_log/ansi/ansi_detector.hpp>
#include <brasa_log/sinks/stack_trace_format.hpp>

#include <chrono>
#include <cstdint>
#include <ctime>
#include <iostream>
#include <utility>

namespace brasa::log {
    namespace {
        const char* level_to_string(LogLevel level) {
            switch (level) {
                case LogLevel::Trace:   return "TRACE";
                case LogLevel::Info:    return "INFO";
                case LogLevel::Warning: return "WARNING";
                case LogLevel::Error:   return "ERROR";
            }
            return "UNKNOWN";
        }

        String format_timestamp(const std::chrono::system_clock::time_point& time) {
            using namespace std::chrono;
            const auto s = floor<seconds>(time);
            const auto ms = duration_cast<milliseconds>(time - s).count();
            const std::time_t tt = system_clock::to_time_t(s);
            std::tm tm{};
#ifdef _WIN32
            localtime_s(&tm, &tt);
#else
            tm = *std::localtime(&tt);
#endif
            return format_text("{:02}:{:02}:{:02}.{:03}", tm.tm_hour, tm.tm_min, tm.tm_sec, ms);
        }

        String colored_symbol(StringView symbol, StringView color, StringView reset) {
            if (color.empty()) return String(symbol);
            return format_text("{}{}{}", color, symbol, reset);
        }

        void remove_ansi_symbols(String& target) {
            String result;
            bool in_escape = false;
            for (const char ch : target) {
                if (ch == '\x1b') {
                    in_escape = true;
                    continue;
                }
                if (in_escape) {
                    if (ch == 'm') {
                        in_escape = false;
                    }
                    continue;
                }
                result += ch;
            }
            target = std::move(result);
        }

        String format_message_lines(StringView msg, StringView color, StringView reset) {
            String result;
            std::uint32_t pos = 0;
            bool first = true;

            while (pos <= msg.size()) {
                const auto nl   = msg.find('\n', pos);
                const auto end  = nl == npos ? msg.size() : nl;
                auto line = msg.substr(pos, end - pos);

                if (first) {
                    result.assign(line);
                    first = false;
                } else if (color.empty()) {
                    result += format_text("\n│ {}", line);
                } else {
                    result += format_text("\n{}│{} {}", color, reset, line);
                }

                if (nl == npos)
                    break;

                pos = nl + 1;
            }
            return result;
        }

#ifdef _WIN32
        /// @brief Write to windows console directly, converting UTF-8 to UTF-16.
        /// @note Because windows write UTF-8 bytes directly to console, characters like `└` `─` becomes `Ôöö` `ÔöÇ`
        bool write_windows_console(std::ostream& stream, StringView utf8) {
            HANDLE handle = nullptr;

            if (&stream == &std::cout)
                handle = GetStdHandle(STD_OUTPUT_HANDLE);
            else if (&stream == &std::cerr)
                handle = GetStdHandle(STD_ERROR_HANDLE);
            else
                return false;

            DWORD mode{};
            if (handle == INVALID_HANDLE_VALUE || !GetConsoleMode(handle, &mode))
                return false; // File, pipe or redirected

            const int size = MultiByteToWideChar(
                CP_UTF8,
                MB_ERR_INVALID_CHARS,
                utf8.data(),
                static_cast<int>(utf8.size()),
                nullptr,
                0
            );

            if (size <= 0)
                return false;

            std::wstring wide(static_cast<std::size_t>(size), L'\0');

            MultiByteToWideChar(
                CP_UTF8,
                MB_ERR_INVALID_CHARS,
                utf8.data(),
                static_cast<int>(utf8.size()),
                wide.data(),
                size
            );

            DWORD written{};
            return WriteConsoleW(
                handle,
                wide.data(),
                static_cast<DWORD>(size),
                &written,
                nullptr
            );
        }
#endif

        void write_message(std::ostream& stream, StringView utf8) {
#ifdef _WIN32
            if (write_windows_console(stream, utf8))
                return;
#endif

            stream.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
            stream.flush();
        }
    }

    ConsoleLogSink::ConsoleLogSink()
        : m_out_stream(&std::cout)
        , m_err_stream(&std::cerr)
    {}

    ConsoleLogSink::ConsoleLogSink(std::ostream& out_stream, std::ostream& err_stream)
        : m_out_stream(&out_stream)
        , m_err_stream(&err_stream)
    {}

    void ConsoleLogSink::write(const LogRecord& log) {
        if (log.level < min_level)
            return;

        constexpr StringView red    = "\x1b[31m";
        constexpr StringView green  = "\x1b[32m";
        constexpr StringView yellow = "\x1b[33m";
        constexpr StringView reset  = "\x1b[0m";

        StringView color;
        std::ostream* stream = m_out_stream;

        switch (log.level) {
            case LogLevel::Trace:
                color = "";
                break;
            case LogLevel::Info:
                color = green;
                break;
            case LogLevel::Warning:
                color = yellow;
                stream = m_err_stream;
                break;
            case LogLevel::Error:
            default:
                color = red;
                stream = m_err_stream;
                break;
        }

        const bool use_trace_top =
            log.desc.primary_location == LogDesc::PrimaryLocation::TraceTop
            && log.trace.has_value()
            && !log.trace->empty();

        String primary;
        std::uint32_t trace_start = 0;

        if (use_trace_top && !log.trace->frames.empty()) {
            primary = format_frame(log.trace->frames[0]);
            trace_start = 1;
        } else if (!log.cpp_call_location.has_value()) {
            primary.clear();
        } else {
            const auto& cpp_location = log.cpp_call_location.value();
            primary = format_text("{}:{}:{}",
                cpp_location.file_name(),
                cpp_location.line(),
                cpp_location.column()
            );

            StringView func_name = cpp_location.function_name();
            if (func_name.find("void __cdecl ") == npos
                || func_name.find("::") != npos
            ) {
                primary += format_text(" in {}", func_name);
            }
        }

        String location_tree;

        if (log.trace.has_value() && log.level >= LogLevel::Warning) {
            Vector<String> entries;
            FormatOptions opts{ .trim_noise = true };
            for (std::uint32_t i = trace_start; i < log.trace->frames.size(); ++i) {
                if (opts.trim_noise && is_noise_frame(log.trace->frames[i]))
                    continue;

                entries.emplace_back(format_frame(log.trace->frames[i]));
            }

            if (!primary.empty())
                location_tree = format_text("\n{} {}", colored_symbol("└─", color, reset), primary);

            for (std::uint32_t i = 0; i < entries.size(); ++i) {
                bool is_last = (i == entries.size() - 1);
                location_tree += format_text("\n{} {}", is_last ? "└─" : "├─", entries[i]);
            }
        } else if (!primary.empty()) {
            location_tree = format_text("\n{} {}", colored_symbol("└─", color, reset), primary);
        }

        auto category_text = log.category != UndefinedCategory
            ? format_text("[{}]", log.category.name)
            : String();

        auto message = format_text("{}[{}][{}]{}{} - {}{}\n",
            color,
            format_timestamp(log.timestamp),
            level_to_string(log.level),
            category_text,
            reset,
            format_message_lines(log.message, color, reset),
            location_tree
        );

        switch (ansi_behavior) {
            case AnsiBehavior::Check:
                if (!supports_ansi())
                    remove_ansi_symbols(message);
                break;
            case AnsiBehavior::ForceNotUse:
                remove_ansi_symbols(message);
                break;
            case AnsiBehavior::ForceUse:
                break;
        }

        write_message(*stream, message);
    }
}
