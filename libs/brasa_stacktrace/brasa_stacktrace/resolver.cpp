#include <brasa_core/span.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/vector.hpp>
#include <brasa_stacktrace/resolver.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <utility>

#ifdef BRASA_CPPTRACE_ENABLED
#include <cpptrace/cpptrace.hpp>
#endif

namespace brasa::stacktrace {
    namespace {
        String address_text(std::uintptr_t address) {
            char text[2 + 2 * sizeof(std::uintptr_t) + 1];
            std::snprintf(text, sizeof(text), "0x%llx", static_cast<unsigned long long>(address));
            return String(text);
        }

        StackTrace address_only_trace(Span<const std::uintptr_t> addresses) {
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
        // cpptrace expects the address one byte earlier, which is still inside the call instruction.
        std::uintptr_t call_address(std::uintptr_t address) {
            return address == 0 ? 0 : address - 1;
        }

        std::uintptr_t return_address(std::uintptr_t address) {
            return address == 0 ? 0 : address + 1;
        }

        // Without a source file, some cpptrace backends put the path of the module in `filename`.
        bool has_module_as_file(const cpptrace::stacktrace_frame& frame) {
            if (frame.line.has_value() || frame.filename.empty())
                return false;

            cpptrace::raw_trace call;
            call.frames.push_back(frame.raw_address);
            const auto objects = call.resolve_object_trace();
            return !objects.frames.empty() && objects.frames[0].object_path == frame.filename;
        }

        StackTrace resolve_calls(const cpptrace::raw_trace& calls) {
            const auto resolved = calls.resolve();

            // cpptrace returns no frames if the lookup fails. Keep the addresses, which an external tool can still resolve.
            if (resolved.frames.empty()) {
                Vector<std::uintptr_t> addresses;
                addresses.reserve(static_cast<std::uint32_t>(calls.frames.size()));
                for (const auto call: calls.frames)
                    addresses.push_back(return_address(call));

                return address_only_trace(addresses);
            }

            StackTrace trace;
            trace.frames.reserve(static_cast<std::uint32_t>(resolved.frames.size()));
            for (const auto& source: resolved.frames) {
                StackFrame frame;
                frame.instruction_address = address_text(return_address(source.raw_address));
                if (has_module_as_file(source))
                    frame.module_name = String(source.filename);
                else
                    frame.file_path.assign(source.filename);

                frame.line = source.line.value_or(0);
                if (source.column.has_value())
                    frame.column = source.column.value();

                if (!source.symbol.empty())
                    frame.function_name = String(source.symbol);

                trace.add_frame(std::move(frame));
            }

            // cpptrace places inlined calls just before the function that contains them and gives them no address.
            // Going from last to first copies the address of that function through several levels of inlining.
            // It can also lose the inline mark, which leaves only the missing address, unless the caller asked for address zero.
            const bool zero_requested = std::ranges::find(calls.frames, cpptrace::frame_ptr{0}) != calls.frames.end();
            for (std::uint32_t index = trace.frames.size() - 1; index > 0; --index) {
                const auto& source = resolved.frames[index - 1];
                if (source.is_inline || (source.raw_address == 0 && !zero_requested))
                    trace.frames[index - 1].instruction_address = trace.frames[index].instruction_address.copy();
            }

            return trace;
        }
#endif
    }

    StackTrace capture_trace([[maybe_unused]] uint32_t skip) {
#ifdef BRASA_CPPTRACE_ENABLED
        // Adds one to also skip the frame of `capture_trace()` itself.
        return resolve_calls(cpptrace::generate_raw_trace(static_cast<std::size_t>(skip) + 1));
#else
        return StackTrace{};
#endif
    }

    StackTrace resolve_trace(Span<const std::uintptr_t> addresses) {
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
