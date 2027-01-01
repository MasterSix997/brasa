#include "fault.hpp"

#include <brasa_core/optional.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/fault/assert.hpp>
#include <brasa_error/fault/detail/transport.hpp>
#include <brasa_error/fault/raise.hpp>
#include <brasa_error/fault/report.hpp>
#include <brasa_error/result.hpp>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <thread>

namespace brasa::err {
    bool has_faults() noexcept {
        return true;
    }

    bool fault_containment_available() noexcept {
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
        return true;
#else
        return false;
#endif
    }

    Fault::Fault(FaultKind kind, detail::ErrorRecord&& error, ContainmentScope min_scope, std::source_location raised_at) noexcept
        : m_kind(kind)
        , m_min_scope(std::max(min_scope, default_min_scope(kind)))
        , m_raised_at(raised_at)
        , m_error(std::move(error)) {
        // Skips this constructor and the inline one that forwards to it.
        if (kind != FaultKind::Integrity)
            m_frame_count = static_cast<std::uint8_t>(detail::capture_frames(m_frames, 2));
    }

    void Fault::escalate(ContainmentScope scope) noexcept {
        m_min_scope = std::max(m_min_scope, scope);
    }

    Error<FaultKind> Fault::into_error() && {
        Error<FaultKind> error(m_kind, m_raised_at);
        detail::set_cause(detail::ErrorAccess::record(error), std::move(m_error));
        return error;
    }
}

namespace brasa::err::detail {
    namespace {
        struct InFlight {
            bool active = false;
            FaultKind kind = FaultKind::Raised;
            std::source_location raised_at;
            StringView target;
        };

        constinit thread_local InFlight t_in_flight;
        std::atomic<AbortHook> g_abort_hook{nullptr};
        std::atomic<IntegrityHook> g_integrity_hook{nullptr};
        static_assert(std::atomic<IntegrityHook>::is_always_lock_free);

        const ContextFrame* find_container(ContainmentScope required) noexcept {
            if (required == ContainmentScope::Process)
                return nullptr;

            for (const ContextFrame* frame = top_frame(); frame; frame = frame->parent) {
                if (frame->contains && *frame->contains >= required)
                    return frame;
            }
            return nullptr;
        }

        ReportEvent fault_event(const Fault& fault, ReportKind kind, StringView context) noexcept {
            ReportEvent event;
            event.kind = kind;
            event.error = fault.error();
            event.fault = fault.kind();
            event.required = fault.min_scope();
            event.context = context;
            event.site = Origin::from(fault.raised_at());
            event.thread = std::this_thread::get_id();
            event.frames = fault.raw_frames();
            return event;
        }

        [[noreturn]] void abort_with(const Fault& fault, bool debug_break, StringView reason) noexcept {
            const String context = context_path();
            ReportEvent event = fault_event(fault, ReportKind::Abort, context);
            event.note = reason;
            dispatch(event);
            if (debug_break)
                break_if_debugger_attached();

            if (const AbortHook hook = g_abort_hook.load(std::memory_order_acquire))
                hook(event);

            std::abort();
        }
    }

    Optional<InFlightFault> fault_in_flight() noexcept {
        if (!t_in_flight.active)
            return none;

        return InFlightFault{t_in_flight.kind, t_in_flight.raised_at, t_in_flight.target};
    }

    void set_abort_hook(AbortHook hook) noexcept {
        g_abort_hook.store(hook, std::memory_order_release);
    }

    void mark_in_flight(const Fault& fault, const ContextFrame& target) noexcept {
        t_in_flight = {true, fault.kind(), fault.raised_at(), frame_name(target)};
    }

    void clear_in_flight() noexcept {
        t_in_flight.active = false;
    }

    void report_if_swallowed(StringView returning_unit) {
        // A unit run by a destructor during unwinding returns normally while the fault is still on its way.
        if (!t_in_flight.active || std::uncaught_exceptions() > 0)
            return;

        const InFlight swallowed = t_in_flight;
        clear_in_flight();

        String note("it was bound for unit ");
        note += swallowed.target;
        note += ", but a catch on the way did not rethrow it; noticed when unit ";
        note += returning_unit;
        note += " returned";
        const String context = context_path();

        ReportEvent event;
        event.kind = ReportKind::Swallowed;
        event.fault = swallowed.kind;
        event.note = note;
        event.context = context;
        event.site = Origin::from(swallowed.raised_at);
        event.thread = std::this_thread::get_id();
        dispatch(event);
    }

    void set_integrity_hook(IntegrityHook hook) noexcept {
        g_integrity_hook.store(hook, std::memory_order_release);
    }

    void integrity_failed(StringView condition, std::source_location site) noexcept {
        write_restricted("[fault] Integrity: ");
        write_restricted(condition.empty() ? "process state is corrupt" : condition);
        write_restricted(" at ");
        write_restricted(site.file_name());
        write_restricted(":");
        char digits[10];
        auto line = site.line();
        auto* end = digits + sizeof(digits);
        auto* cursor = end;
        do {
            *--cursor = static_cast<char>('0' + line % 10);
            line /= 10;
        } while (line != 0);
        write_restricted(StringView(cursor, static_cast<std::uint32_t>(end - cursor)));
        write_restricted("\n");
        if (const IntegrityHook hook = g_integrity_hook.load(std::memory_order_acquire))
            hook();

        std::abort();
    }

    void raise_fault(Fault&& fault) {
        if (fault.kind() == FaultKind::Integrity)
            integrity_failed(StringView{}, fault.raised_at());

        contaminate_frames();
        if (std::uncaught_exceptions() > 0)
            abort_with(fault, false, "raised while another exception was unwinding");

        const ErrorView error = fault.error();
        const PolicyQuery query{
            .fault = fault.kind(),
            .min_scope = fault.min_scope(),
            .domain = error.domain(),
            .code = error.code(),
            .site = Origin::from(fault.raised_at()),
        };
        const Resolution resolution = resolve(query);
        fault.escalate(resolution.required);

        const ContextFrame* target = find_container(fault.min_scope());
        if (!target) {
            const StringView reason = fault.min_scope() == ContainmentScope::Process
                ? "Process faults are never contained"
                : "no execution unit contains it";
            abort_with(fault, resolution.debug_break, reason);
        }

#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
        if (resolution.report) {
            const String context = context_path();
            ReportEvent event = fault_event(fault, ReportKind::Fault, context);
            event.contained_by = frame_name(*target);
            dispatch(event);
        }
        if (resolution.debug_break)
            break_if_debugger_attached();

        mark_in_flight(fault, *target);
        throw FaultSignal{std::make_shared<Fault>(std::move(fault)), target}; // NOLINT(*-exception-baseclass)
#else
        abort_with(fault, resolution.debug_break, "containment is unavailable in a build without exceptions");
#endif
    }

    void raise_failed_unwrap(ErrorRecord&& error, std::source_location site) {
        raise_fault(Fault(FaultKind::UnhandledError, std::move(error), default_min_scope(FaultKind::UnhandledError), site));
    }

    void assert_failed(FaultKind kind, StringView condition, std::source_location site, String message) {
        if (kind == FaultKind::Integrity)
            integrity_failed(condition, site);

        Error<AssertCode> error(kind == FaultKind::Unreachable ? AssertCode::Unreachable : AssertCode::Failed, site);
        if (!message.empty())
            error.set_message(std::move(message));

        if (!condition.empty())
            error.add_field("condition", condition);

        raise_fault(Fault(kind, std::move(error), default_min_scope(kind), site));
    }
}
