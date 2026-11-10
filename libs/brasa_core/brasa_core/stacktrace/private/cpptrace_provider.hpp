#pragma once
#include <brasa_core/stacktrace/stack_trace.hpp>
#include <cpptrace/cpptrace.hpp>

namespace brasa::core {
    class CppTraceProvider final : public IStackTraceProvider {
    public:
        explicit CppTraceProvider(const uint32_t skip = 0)
            : m_skip(skip)
        {}

        [[nodiscard]] StackTrace capture() const override {
            StackTrace trace;

            const auto resolved = cpptrace::generate_trace(m_skip + 1);

            for (const auto& raw_frame : resolved.frames) {
                StackFrame frame;

                frame.source = StackFrameSource::Native;
                frame.file_path = raw_frame.filename;
                frame.line = raw_frame.line.value_or(0);

                if (raw_frame.column.has_value())
                    frame.column = raw_frame.column.value();

                if (!raw_frame.symbol.empty())
                    frame.function_name = raw_frame.symbol;

                trace.add_frame(std::move(frame));
            }

            return trace;
        }

    private:
        uint32_t m_skip;
    };
}