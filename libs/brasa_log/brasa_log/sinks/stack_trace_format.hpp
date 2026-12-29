#pragma once
#include <brasa_stacktrace/stack_trace.hpp>

#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace brasa::log {
    struct FormatOptions {
        bool trim_noise = true;
        size_t max_frames = std::numeric_limits<size_t>::max();
    };

    [[nodiscard]] inline bool is_noise_frame(const stacktrace::StackFrame& frame) {
        if (frame.file_path.empty() || frame.line == 0)
            return true;

        constexpr std::string_view path_patterns[] = {
            "googletest\\googletest\\src",
            "googletest/googletest/src",
            "googletest\\googletest\\include",
            "googletest/googletest/include",
            "vctools\\crt\\vcstartup",
            "gtest_main.cc",
        };

        for (auto p : path_patterns) {
            if (frame.file_path.find(p) != std::string::npos)
                return true;
        }

        if (frame.function_name.has_value()) {
            constexpr std::string_view symbol_patterns[] = {
                "BaseThreadInitThunk",
                "RtlUserThreadStart",
            };

            for (auto p : symbol_patterns) {
                if (frame.function_name->find(p) != std::string::npos)
                    return true;
            }
        }

        return false;
    }

    [[nodiscard]] inline std::string format_frame(const stacktrace::StackFrame& frame) {
        std::string s;
        if (!frame.file_path.empty())
            s = std::format("{}:{}:{}", frame.file_path, frame.line, frame.column.value_or(0));
        else if (frame.module_name.has_value())
            s = *frame.module_name;
        else if (frame.instruction_address.has_value())
            s = *frame.instruction_address;

        if (frame.function_name.has_value()) {
            if (!s.empty())
                s += " in ";

            s += *frame.function_name;
        }
        return s.empty() ? "<unknown>" : s;
    }

    [[nodiscard]] inline std::string format_as_tree(
        std::string_view primary_entry,
        const stacktrace::StackTrace& trace,
        size_t start_index = 0,
        FormatOptions opts = {}
    ) {
        std::vector<std::string> entries;
        entries.emplace_back(primary_entry);

        for (size_t i = start_index; i < trace.frames.size(); ++i) {
            if (entries.size() - 1 >= opts.max_frames)
                break;

            if (opts.trim_noise && is_noise_frame(trace.frames[i]))
                continue;

            entries.emplace_back(format_frame(trace.frames[i]));
        }

        std::string result;
        for (size_t i = 0; i < entries.size(); ++i) {
            const bool is_last = (i == entries.size() - 1);
            if (i == 0)
                result += std::format("└─ {}", entries[i]);
            else if (is_last)
                result += std::format("\n└─ {}", entries[i]);
            else
                result += std::format("\n├─ {}", entries[i]);
        }
        return result;
    }
}
