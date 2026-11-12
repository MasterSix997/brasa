#include "unit.hpp"

#include <brasa_error/fault/detail/transport.hpp>

namespace brasa::err::detail {
    namespace {
        class OpenFrame {
        public:
            explicit OpenFrame(ContextFrame& frame) noexcept : m_frame(frame) { push_frame(m_frame); }
            ~OpenFrame() { pop_frame(m_frame); }

            OpenFrame(const OpenFrame&) = delete;
            OpenFrame& operator=(const OpenFrame&) = delete;

        private:
            ContextFrame& m_frame;
        };
    }

    UnitOutcome run_unit(const UnitOptions& options, void (*body)(void*), void* state) {
        ContextFrame frame{.name = options.name, .contains = options.contains, .policy = options.policy};
        {
            OpenFrame open(frame);
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
            try {
                body(state);
            } catch (FaultSignal& signal) {
                if (signal.target != &frame)
                    throw;

                clear_in_flight();
                return UnitOutcome(std::move(*signal.fault), frame.contamination);
            }
#else
            body(state);
#endif
        }
        report_if_swallowed(frame_name(frame));
        return UnitOutcome(frame.contamination);
    }
}
