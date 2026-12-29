#include <brasa_stacktrace/resolver.hpp>

#include <cstddef>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#ifdef BRASA_CPPTRACE_ENABLED
#include <cpptrace/cpptrace.hpp>
#endif

namespace brasa::stacktrace {
    namespace {
        std::string address_text(std::uintptr_t address) {
            char text[2 + 2 * sizeof(std::uintptr_t) + 1];
            std::snprintf(text, sizeof(text), "0x%llx", static_cast<unsigned long long>(address));
            return text;
        }

        StackTrace address_only_trace(std::span<const std::uintptr_t> addresses) {
            StackTrace trace;
            for (const std::uintptr_t address: addresses) {
                StackFrame frame;
                frame.instruction_address = address_text(address);
                trace.add_frame(std::move(frame));
            }

            return trace;
        }

#ifdef BRASA_CPPTRACE_ENABLED
        // A return address points to the instruction after the call, which can belong to the next line or even to another function.
        // cpptrace looks up the address before it, which is inside the call.
        std::uintptr_t call_address(std::uintptr_t address) {
            return address == 0 ? 0 : address - 1;
        }

        std::uintptr_t return_address(std::uintptr_t address) {
            return address == 0 ? 0 : address + 1;
        }

        StackTrace resolve_calls(const cpptrace::raw_trace& calls) {
            const auto resolved = calls.resolve();

            // cpptrace returns no frames when the lookup fails. The addresses can still be resolved later, outside the process.
            if (resolved.frames.empty()) {
                std::vector<std::uintptr_t> addresses;
                addresses.reserve(calls.frames.size());
                for (const auto call: calls.frames)
                    addresses.push_back(return_address(call));

                return address_only_trace(addresses);
            }

            StackTrace trace;
            trace.frames.reserve(resolved.frames.size());
            for (const auto& source: resolved.frames) {
                StackFrame frame;
                frame.instruction_address = address_text(return_address(source.raw_address));
                frame.file_path = source.filename;
                frame.line = source.line.value_or(0);
                if (source.column.has_value())
                    frame.column = source.column.value();

                if (!source.symbol.empty())
                    frame.function_name = source.symbol;

                trace.add_frame(std::move(frame));
            }

            // Inlined calls come without an address, just before the frame of the function that contains them.
            for (std::size_t index = trace.frames.size() - 1; index > 0; --index) {
                if (resolved.frames[index - 1].is_inline)
                    trace.frames[index - 1].instruction_address = trace.frames[index].instruction_address;
            }

            return trace;
        }
#endif
    }

    StackTrace capture_trace([[maybe_unused]] uint32_t skip, const std::source_location&) {
#ifdef BRASA_CPPTRACE_ENABLED
        // This function is a frame too, and does not count toward the caller's `skip`.
        return resolve_calls(cpptrace::generate_raw_trace(static_cast<std::size_t>(skip) + 1));
#else
        return StackTrace{};
#endif
    }

    StackTrace resolve_trace(std::span<const std::uintptr_t> addresses) {
#ifdef BRASA_CPPTRACE_ENABLED
        cpptrace::raw_trace calls;
        calls.frames.reserve(addresses.size());
        for (const std::uintptr_t address: addresses)
            calls.frames.push_back(call_address(address));

        return resolve_calls(calls);
#else
        return address_only_trace(addresses);
#endif
    }
}
