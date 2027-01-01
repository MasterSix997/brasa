#pragma once

#include <brasa_core/optional.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/type/relocatable.hpp>
#include <brasa_core/vector.hpp>

#include <cstddef>
#include <cstdint>
#include <utility>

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
    ///
    /// Copies are explicit, through `copy()`.
    struct StackFrame {
        StackFrameSource source = StackFrameSource::Native;

        String file_path = {};
        uint32_t line = 0;
        Optional<uint32_t> column = {};

        Optional<String> function_name = {};
        Optional<String> module_name = {};
        Optional<String> instruction_address = {};

        [[nodiscard]] StackFrame copy() const {
            return {
                .source = source,
                .file_path = file_path.copy(),
                .line = line,
                .column = column,
                .function_name = function_name.copy(),
                .module_name = module_name.copy(),
                .instruction_address = instruction_address.copy(),
            };
        }
    };
}

BRASA_TRIVIALLY_RELOCATABLE(brasa::stacktrace::StackFrame);

namespace brasa::stacktrace {
    /// @brief Stores the frames of a call stack, from newest to oldest.
    ///
    /// `add_frame()` appends to the end, so the newest frame must be added first.
    ///
    /// Copies are explicit, through `copy()`.
    struct StackTrace {
        Vector<StackFrame> frames;

        [[nodiscard]] bool empty() const {
            return frames.empty();
        }

        [[nodiscard]] size_t size() const {
            return frames.size();
        }

        void add_frame(StackFrame frame) {
            frames.push_back(std::move(frame));
        }

        [[nodiscard]] StackTrace copy() const {
            return {.frames = frames.copy()};
        }
    };
}

BRASA_TRIVIALLY_RELOCATABLE(brasa::stacktrace::StackTrace);

namespace brasa::stacktrace {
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
