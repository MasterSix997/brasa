#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace brasa::stacktrace {
    enum class StackFrameSource : uint8_t {
        Native,
        Script,
        External,
    };

    /// @brief Describes one frame of a stack trace.
    ///
    /// A frame can be incomplete. An empty `file_path`, a zero `line` or an empty optional means that the value is unknown.
    /// `module_name` is the path of the executable or library that contains the code. It is filled only if the source file is unknown.
    struct StackFrame {
        StackFrameSource source = StackFrameSource::Native;

        std::string file_path = {};
        uint32_t line = 0;
        std::optional<uint32_t> column = {};

        std::optional<std::string> function_name = {};
        std::optional<std::string> module_name = {};
        std::optional<std::string> instruction_address = {};
    };

    /// @brief Stores the frames of a call stack, from newest to oldest.
    ///
    /// `add_frame()` appends to the end, so the newest frame must be added first.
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

    /// @brief Provides stack traces, either captured on demand or stored earlier.
    class IStackTraceProvider {
    public:
        virtual ~IStackTraceProvider() = default;

        /// @brief Returns a stack trace with the newest frame first.
        ///
        /// @return An empty trace if no frames are available.
        [[nodiscard]] virtual StackTrace capture() const = 0;
    };
}
