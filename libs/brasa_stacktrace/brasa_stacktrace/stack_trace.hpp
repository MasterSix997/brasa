#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace brasa::stacktrace {
    enum class StackFrameSource : uint8_t {
        Native,
        Script,
        External,
    };

    /// @brief Carries one native, script or external frame for diagnostics.
    ///
    /// Producers can supply partial frames. Check which fields are available before displaying a function or source location.
    /// An empty `file_path` means the file is unknown, and a zero `line` means the line is unknown.
    struct StackFrame {
        StackFrameSource source = StackFrameSource::Native;

        std::string file_path = {};
        uint32_t line = 0;
        std::optional<uint32_t> column = {};

        std::optional<std::string> function_name = {};
        std::optional<std::string> module_name = {};
        std::optional<std::string> instruction_address = {};
        std::optional<std::string> code_snippet = {};

        std::optional<std::string> symbol_name = {};
        std::optional<std::string> source_name = {};
    };

    /// @brief Owns the frames of a diagnostic stack.
    ///
    /// The first frame is the newest. `add_frame()` appends without reordering, so add frames from newest to oldest.
    struct StackTrace {
        std::vector<StackFrame> frames;

        [[nodiscard]] bool empty() const {
            return frames.empty();
        }

        [[nodiscard]] size_t size() const {
            return frames.size();
        }

        void add_frame(StackFrame frame) {
            frames.emplace_back(std::move(frame));
        }
    };

    /// @brief Supplies diagnostic stack traces from a live or stored source.
    class IStackTraceProvider {
    public:
        virtual ~IStackTraceProvider() = default;

        /// @brief Returns an owned trace with the newest frame first.
        ///
        /// The caller can keep the trace after the provider is destroyed. The trace can be empty when no frames are available.
        [[nodiscard]] virtual StackTrace capture() const = 0;
    };
}
