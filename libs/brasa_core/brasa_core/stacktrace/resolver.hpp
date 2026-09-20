#pragma once
#include <source_location>
#include <brasa_core/stacktrace/stack_trace.hpp>

namespace brasa::core {
    [[nodiscard]] StackTrace capture_trace(
        uint32_t skip = 0,
        const std::source_location& = std::source_location::current()
    );
}
