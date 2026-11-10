#pragma once
#include <cstdint>
#include <source_location>
#include <span>
#include <brasa_core/stacktrace/stack_trace.hpp>

namespace brasa::core {
    [[nodiscard]] StackTrace capture_trace(
        uint32_t skip = 0,
        const std::source_location& = std::source_location::current()
    );

    /// @brief Resolves return addresses captured earlier, newest first, into frames with symbols and source lines.
    /// @note Every frame has `instruction_address`. Symbol and source line are filled only when they can be resolved.
    [[nodiscard]] StackTrace resolve_trace(std::span<const std::uintptr_t> addresses);
}
