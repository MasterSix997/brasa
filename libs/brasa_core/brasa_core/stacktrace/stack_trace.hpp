#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace brasa::core {
    enum class StackFrameSource : uint8_t {
        Native,
        Script,
        External,
    };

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

    struct StackTrace {
        /// @note Newest first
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

    class IStackTraceProvider {
    public:
        virtual ~IStackTraceProvider() = default;

        [[nodiscard]] virtual StackTrace capture() const = 0;
    };
}
