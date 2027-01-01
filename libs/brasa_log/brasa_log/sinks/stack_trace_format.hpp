#pragma once
#include <brasa_core/span.hpp>
#include <brasa_core/std_format.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/vector.hpp>
#include <brasa_stacktrace/stack_trace.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

namespace brasa::log {
    /// @brief Selects the frames that `format_as_tree()` shows.
    struct FormatOptions {
        /// @brief Leaves out the frames for which `is_noise_frame()` returns `true`.
        bool trim_noise = true;

        /// @brief Maximum number of frames to show. The primary entry and the frames left out by `trim_noise` do not count.
        size_t max_frames = std::numeric_limits<size_t>::max();
    };

    /// @brief Returns whether a frame can be hidden because it does not help to locate a problem.
    ///
    /// Returns `true` for frames without a source file or line, and for the frames of GoogleTest and of the Windows startup code.
    [[nodiscard]] inline bool is_noise_frame(const stacktrace::StackFrame& frame) {
        if (frame.file_path.empty() || frame.line == 0)
            return true;

        constexpr StringView path_patterns[] = {
            "googletest\\googletest\\src",
            "googletest/googletest/src",
            "googletest\\googletest\\include",
            "googletest/googletest/include",
            "vctools\\crt\\vcstartup",
            "gtest_main.cc",
        };

        for (auto p : path_patterns) {
            if (frame.file_path.view().find(p) != npos)
                return true;
        }

        if (frame.function_name.has_value()) {
            constexpr StringView symbol_patterns[] = {
                "BaseThreadInitThunk",
                "RtlUserThreadStart",
            };

            for (auto p : symbol_patterns) {
                if (frame.function_name->view().find(p) != npos)
                    return true;
            }
        }

        return false;
    }

    /// @brief Returns a single line of text with the source location and the function of a frame.
    ///
    /// A line or column that is unknown is left out.
    /// If the source file is unknown, shows the path of the module. If the module is also unknown, shows the instruction address.
    [[nodiscard]] inline String format_frame(const stacktrace::StackFrame& frame) {
        String s;
        if (!frame.file_path.empty()) {
            s.assign(frame.file_path);
            if (frame.line != 0) {
                s += format_text(":{}", frame.line);
                if (frame.column.has_value())
                    s += format_text(":{}", *frame.column);
            }
        } else if (frame.module_name.has_value())
            s.assign(*frame.module_name);
        else if (frame.instruction_address.has_value())
            s.assign(*frame.instruction_address);

        if (frame.function_name.has_value()) {
            if (!s.empty())
                s += " in ";

            s += *frame.function_name;
        }
        if (s.empty())
            s.assign("<unknown>");

        return s;
    }

    /// @brief Returns a text with one frame per line, drawn as a tree.
    ///
    /// @param primary_entry Text of the first line, before the frames.
    /// @param trace The stack trace to show.
    /// @param start_index Index of the first frame to show. Use 1 if `primary_entry` already describes the newest frame.
    /// @param opts Selects which of the remaining frames are shown.
    [[nodiscard]] inline String format_as_tree(
        StringView primary_entry,
        const stacktrace::StackTrace& trace,
        std::uint32_t start_index = 0,
        FormatOptions opts = {}
    ) {
        Vector<String> entries;
        entries.emplace_back(primary_entry);

        for (std::uint32_t i = start_index; i < trace.frames.size(); ++i) {
            if (entries.size() - 1 >= opts.max_frames)
                break;

            if (opts.trim_noise && is_noise_frame(trace.frames[i]))
                continue;

            entries.emplace_back(format_frame(trace.frames[i]));
        }

        String result;
        for (std::uint32_t i = 0; i < entries.size(); ++i) {
            const bool is_last = (i == entries.size() - 1);
            if (i == 0)
                result += format_text("└─ {}", entries[i]);
            else if (is_last)
                result += format_text("\n└─ {}", entries[i]);
            else
                result += format_text("\n├─ {}", entries[i]);
        }
        return result;
    }
}
