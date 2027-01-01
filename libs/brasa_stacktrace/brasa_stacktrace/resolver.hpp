#pragma once
#include <brasa_core/span.hpp>
#include <brasa_stacktrace/stack_trace.hpp>
#include <cstdint>

namespace brasa::stacktrace {
    /// @brief Captures the native stack of the calling thread and looks up the function and source line of each frame.
    ///
    /// The trace starts at the caller.
    /// `instruction_address` holds the return address in hexadecimal, even if the function and the source line are unknown.
    ///
    /// @param skip Number of frames to remove, starting from the newest, for example to hide a logging wrapper.
    /// An inlined function does not count, because it shares the frame of the function that contains it.
    /// @return An empty trace if the library was built without native stack capture.
    /// @note Cost: searches the debug information for every frame. To defer that work, store the return addresses and
    /// call `resolve_trace()` when the trace is needed.
    [[nodiscard]] StackTrace capture_trace(uint32_t skip = 0);

    /// @brief Looks up the function and source line of return addresses captured earlier in this process.
    ///
    /// Each frame has the source line of the call, not of the instruction at the return address.
    /// `instruction_address` holds the original address in hexadecimal.
    /// The trace can have more frames than `addresses`, because an inlined call can get its own frame.
    /// The address of that frame is the one of the function that contains the call.
    ///
    /// @param addresses Return addresses ordered from newest to oldest, as returned by `backtrace()` or `CaptureStackBackTrace()`.
    /// @return One frame per address with only `instruction_address`, if the lookup fails or the library was built without it.
    /// @pre The modules that contain the addresses are still loaded. Otherwise, the function and the source line can be missing or wrong.
    /// @note Cost: searches the debug information for every address.
    [[nodiscard]] StackTrace resolve_trace(Span<const std::uintptr_t> addresses);
}
