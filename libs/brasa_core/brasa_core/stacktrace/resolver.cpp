#include "resolver.hpp"

#include <cstdio>
#include <string>
#include <tuple>

#ifdef BRASA_CPPTRACE_ENABLED
#include <brasa_core/stacktrace/private/cpptrace_provider.hpp>
#endif

namespace brasa::core {
    [[nodiscard]] StackTrace capture_trace(
        uint32_t skip,
        const std::source_location&
    ) {
#ifdef BRASA_CPPTRACE_ENABLED
            return CppTraceProvider(skip + 1).capture();
#else
            std::ignore = skip;
            return StackTrace{};
#endif
    }

    namespace {
        std::string address_text(std::uintptr_t address) {
            char text[2 + 2 * sizeof(std::uintptr_t) + 1];
            std::snprintf(text, sizeof(text), "0x%llx", static_cast<unsigned long long>(address));
            return text;
        }
    }

    StackTrace resolve_trace(std::span<const std::uintptr_t> addresses) {
        StackTrace trace;
#ifdef BRASA_CPPTRACE_ENABLED
        cpptrace::raw_trace raw;
        raw.frames.assign(addresses.begin(), addresses.end());
        for (const auto& resolved : raw.resolve().frames) {
            StackFrame frame;
            frame.instruction_address = address_text(resolved.raw_address);
            frame.file_path = resolved.filename;
            frame.line = resolved.line.value_or(0);
            if (resolved.column.has_value())
                frame.column = resolved.column.value();

            if (!resolved.symbol.empty())
                frame.function_name = resolved.symbol;

            trace.add_frame(std::move(frame));
        }
#else
        for (const std::uintptr_t address : addresses) {
            StackFrame frame;
            frame.instruction_address = address_text(address);
            trace.add_frame(std::move(frame));
        }
#endif
        return trace;
    }
}
