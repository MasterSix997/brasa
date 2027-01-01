#pragma once

#include <brasa_core/optional.hpp>
#include <brasa_core/span.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_stacktrace/stack_trace.hpp>
#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/error.hpp>
#include <brasa_error/detail/error_view.hpp>
#include <brasa_error/detail/record.hpp>
#include <brasa_error/export.h>
#include <brasa_error/fault/fault.hpp>
#include <brasa_error/fault/policy.hpp>
#include <brasa_error/format.hpp>

#include <cstdint>
#include <memory>
#include <source_location>
#include <thread>
#include <type_traits>
#include <utility>

namespace brasa::err {
    enum class ReportKind : std::uint8_t {
        /// @brief A call to `report`.
        Report,
        /// @brief A fault on its way to the unit that contains it.
        Fault,
        /// @brief A fault that a catch on the way did not rethrow.
        Swallowed,
        /// @brief A fault no unit may contain. The process aborts after the sinks return.
        Abort,
    };

    /// @brief Everything sinks get about one report or fault.
    /// @warning Valid only during the call to `ReportSink::write`. Copy what you need to keep.
    class BRASA_ERROR_API ReportEvent {
    public:
        ReportKind kind = ReportKind::Report;
        /// @brief Empty for a Swallowed event, whose fault no longer exists.
        Optional<ErrorView> error;
        /// @brief Empty for a Report event.
        Optional<FaultKind> fault;
        /// @brief Scope the fault needs after the policy. Empty for a Report event.
        Optional<ContainmentScope> required;
        /// @brief Name of the unit that will contain the fault, for a Fault event.
        StringView contained_by;
        /// @brief Why the process aborts, for an Abort event, or how the fault was lost, for a Swallowed event.
        StringView note;
        /// @brief The context path when the event happened.
        StringView context;
        /// @brief Records the fault's raise site, or the reported error's origin.
        Origin site{};
        std::thread::id thread;
        /// @brief Return addresses captured at the raise, or at the error's origin for a report.
        Span<const std::uintptr_t> frames;

        /// @brief The frames resolved to symbols and source lines.
        /// @note Resolved on the first call and shared by every later call and sink for this event. Resolving is slow.
        [[nodiscard]] const stacktrace::StackTrace& stack() const;

    private:
        mutable Optional<stacktrace::StackTrace> m_stack;
    };

    /// @brief Describes an event with its context, resolution and resolved stack.
    [[nodiscard]] BRASA_ERROR_API String describe(const ReportEvent& event);

    /// @brief Receives report and fault events for an editor, log or IDE.
    /// @note Thread safety: write may run concurrently on different threads. The sink synchronizes its own state.
    class ReportSink {
    public:
        virtual ~ReportSink() = default;

        /// @brief Called on the thread that reported, with no library lock held, so sinks may block or take their own locks.
        /// @note A report raised from inside a sink goes straight to stderr instead of to the sinks again.
        /// @warning Must not throw or raise: a fault leaving here terminates the process.
        virtual void write(const ReportEvent& event) noexcept = 0;
    };

    /// @brief Keeps a sink registered until destroyed or reset.
    class BRASA_ERROR_API SinkRegistration {
    public:
        SinkRegistration() noexcept = default;
        explicit SinkRegistration(std::shared_ptr<ReportSink> sink) noexcept : m_sink(std::move(sink)) {}
        ~SinkRegistration() { reset(); }

        SinkRegistration(SinkRegistration&& other) noexcept : m_sink(std::move(other.m_sink)) {}
        SinkRegistration& operator=(SinkRegistration&& other) noexcept;
        SinkRegistration(const SinkRegistration&) = delete;
        SinkRegistration& operator=(const SinkRegistration&) = delete;

        /// @brief Unregisters the sink from later dispatch snapshots.
        /// @note Snapshots already taken may still invoke it after this call returns.
        void reset() noexcept;

    private:
        std::shared_ptr<ReportSink> m_sink;
    };

    /// @brief Registers a sink for every thread. Sinks receive events in registration order.
    [[nodiscard]] BRASA_ERROR_API SinkRegistration add_report_sink(std::shared_ptr<ReportSink> sink);

    namespace detail {
        /// @brief Counts the report on the open units and asks the policy; empty when the report must not be written.
        [[nodiscard]] BRASA_ERROR_API Optional<Resolution> begin_report(
            std::uint64_t domain,
            std::uint32_t code,
            Origin site
        ) noexcept;
        BRASA_ERROR_API void emit_report(ErrorView error, const Resolution& resolution);
    }

    /// @brief Reports an error and goes on. The error is not consumed.
    template<typename Spec>
    void report(const Error<Spec>& error) {
        const ErrorView view = error.view();
        if (const auto resolution = detail::begin_report(view.domain(), view.code(), view.origin()))
            detail::emit_report(view, *resolution);
    }

    /// @brief Reports an error code and goes on.
    /// @note The error, and any stack capture that comes with it, is only created when the policy writes the report.
    template<ErrorDomain Domain>
    void report(Domain code, std::source_location site = std::source_location::current()) {
        if (const auto resolution = detail::begin_report(domain_id<Domain>(), static_cast<std::uint32_t>(code), Origin::from(site)))
            detail::emit_report(Error<Domain>(code, site).view(), *resolution);
    }

    /// @brief Reports an error code with a formatted message and goes on.
    ///
    /// @code
    /// err::report(AssetError::Missing, "texture '{}' missing, using the fallback", path);
    /// @endcode
    ///
    /// @note The arguments are evaluated by the caller, but the message is only formatted when the policy writes the report.
    template<ErrorDomain Domain, typename... Args>
    void report(Domain code, detail::FormatWithOrigin<std::type_identity_t<Args>...> format, Args&&... args) {
        const Origin site = Origin::from(format.origin);
        if (const auto resolution = detail::begin_report(domain_id<Domain>(), static_cast<std::uint32_t>(code), site))
            detail::emit_report(fail(code, format, std::forward<Args>(args)...).view(), *resolution);
    }
}
