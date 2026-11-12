#pragma once

#include <brasa_error/fault/context.hpp>
#include <brasa_error/fault/fault.hpp>
#include <brasa_error/fault/policy.hpp>
#include <brasa_error/fault/report.hpp>

#include <memory>
#include <optional>
#include <source_location>
#include <string_view>

namespace brasa::err::detail {
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
    /// @brief Deliberately unrelated to std::exception, so a `catch (std::exception&)` in other code does not take it.
    /// @note Copies share the move-only Fault so exception_ptr can retain the transport signal.
    struct FaultSignal {
        std::shared_ptr<Fault> fault;
        const ContextFrame* target;
    };
#endif

    void mark_in_flight(const Fault& fault, const ContextFrame& target) noexcept;
    void clear_in_flight() noexcept;
    void report_if_swallowed(std::string_view returning_unit);

    struct InFlightFault {
        FaultKind kind;
        std::source_location raised_at;
        std::string_view target;
    };

    /// @brief The fault of the current thread that is unwinding toward its unit, if any.
    [[nodiscard]] std::optional<InFlightFault> fault_in_flight() noexcept;

    /// @brief Called after an Abort event reaches the sinks and before the process aborts.
    using AbortHook = void (*)(const ReportEvent& event) noexcept;
    void set_abort_hook(AbortHook hook) noexcept;
    using IntegrityHook = void (*)() noexcept;
    void set_integrity_hook(IntegrityHook hook) noexcept;
    void write_restricted(std::string_view text) noexcept;

    /// @brief Asks the innermost policy, or the default one, and keeps the required scope at or above the minimum.
    [[nodiscard]] Resolution resolve(const PolicyQuery& query) noexcept;
    /// @brief Counts one report or fault on every open frame.
    void contaminate_frames() noexcept;

    /// @brief Delivers an event to the sinks, or to stderr when there are none or when called from inside a sink.
    void dispatch(const ReportEvent& event) noexcept;

    void break_if_debugger_attached() noexcept;

    [[nodiscard]] std::string_view scope_name(ContainmentScope scope) noexcept;
    [[nodiscard]] std::string_view frame_name(const ContextFrame& frame) noexcept;
    void write_stderr(std::string_view text) noexcept;
}
