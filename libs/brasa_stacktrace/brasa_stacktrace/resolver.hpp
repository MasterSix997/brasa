#pragma once
#include <brasa_stacktrace/stack_trace.hpp>
#include <cstdint>
#include <source_location>
#include <span>

namespace brasa::stacktrace {
    /// @brief Captures and resolves the calling thread's native stack.
    ///
    /// `skip` omits caller frames starting with the newest. Use it to start the trace above a diagnostic wrapper.
    /// The source location argument is ignored, so it does not supply a fallback frame.
    ///
    /// Each frame has the return address of its call in `instruction_address`, even when the function name or source location is unknown.
    ///
    /// @return An empty trace without cpptrace (`BRASA_FEATURE_STACKTRACE_CPPTRACE` off).
    [[nodiscard]] StackTrace capture_trace(uint32_t skip = 0, const std::source_location& = std::source_location::current());

    /// @brief Looks up frame details for return addresses captured earlier.
    ///
    /// Supply `addresses` newest first, as returned by `backtrace()` or `CaptureStackBackTrace()`. The trace preserves that order.
    /// Each frame reports the line of the call, and keeps the original address in hexadecimal in `instruction_address`.
    /// Inlined calls add frames of their own, with the address of the function that contains them.
    ///
    /// Without cpptrace, or if its lookup fails, returns one address-only frame per input address.
    ///
    /// @return An empty trace if `addresses` is empty.
    [[nodiscard]] StackTrace resolve_trace(std::span<const std::uintptr_t> addresses);
}
