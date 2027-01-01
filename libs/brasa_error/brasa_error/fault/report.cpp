#include "report.hpp"

#include <brasa_core/optional.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_stacktrace/resolver.hpp>
#include <brasa_error/fault/context.hpp>
#include <brasa_error/fault/detail/transport.hpp>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace brasa::err {
    namespace {
        struct SinkLease {
            std::shared_ptr<ReportSink> sink;
        };

        std::mutex g_sinks_mutex;
        std::vector<std::shared_ptr<ReportSink>> g_sinks;
        thread_local bool t_dispatching = false;

        void append_number(String& out, std::uint64_t value) {
            char buffer[24];
            const auto converted = std::to_chars(buffer, buffer + sizeof(buffer), value);
            out.append(StringView(buffer, static_cast<std::uint32_t>(converted.ptr - buffer)));
        }

        void append_site(String& out, Origin site) {
            const StringView function = site.function ? site.function : "";
            if (!function.empty()) {
                out += function;
                out += " (";
            }
            out += site.file ? site.file : "";
            out += ':';
            append_number(out, site.line);
            if (!function.empty())
                out += ')';
        }

        void append_kind(String& out, FaultKind kind) {
            out += domain_info<FaultKind>().code_name(static_cast<std::uint32_t>(kind));
        }

        void append_indented_error(String& out, ErrorView error) {
            const String text = describe(error);
            out += "\n  ";
            for (const char c : text) {
                out += c;
                if (c == '\n')
                    out += "  ";
            }
        }

        void append_stack(String& out, const ReportEvent& event) {
            if (event.frames.empty())
                return;

            out += "\n  stack:";
            std::uint64_t index = 0;
            for (const stacktrace::StackFrame& frame : event.stack().frames) {
                out += "\n    #";
                append_number(out, index++);
                out += ' ';
                if (frame.function_name) {
                    out += *frame.function_name;
                    if (!frame.file_path.empty()) {
                        out += " (";
                        out += frame.file_path;
                        out += ':';
                        append_number(out, frame.line);
                        out += ')';
                    } else if (frame.module_name) {
                        out += " (";
                        out += *frame.module_name;
                        out += ')';
                    }
                } else if (frame.instruction_address) {
                    out += *frame.instruction_address;
                } else {
                    out += '?';
                }
            }
        }
    }

    String describe(const Fault& fault) {
        String out("[fault] ");
        append_kind(out, fault.kind());
        out += " at ";
        append_site(out, Origin::from(fault.raised_at()));
        append_indented_error(out, fault.error());
        return out;
    }

    const stacktrace::StackTrace& ReportEvent::stack() const {
        if (!m_stack)
            m_stack = stacktrace::resolve_trace(frames);

        return *m_stack;
    }

    String describe(const ReportEvent& event) {
        String out;
        if (event.kind == ReportKind::Swallowed) {
            out += "[fault] swallowed ";
            if (event.fault)
                append_kind(out, *event.fault);

            out += " raised at ";
            append_site(out, event.site);
            out += "\n  ";
            out += event.note;
        } else {
            if (event.kind == ReportKind::Report) {
                out += "[report] at ";
            } else {
                out += "[fault] ";
                if (event.fault)
                    append_kind(out, *event.fault);

                out += " at ";
            }
            append_site(out, event.site);
            if (event.error)
                append_indented_error(out, *event.error);
        }

        if (!event.context.empty()) {
            out += "\n  context: ";
            out += event.context;
        }

        if (event.kind == ReportKind::Fault || event.kind == ReportKind::Abort) {
            out += "\n  resolution: required ";
            out += event.required ? detail::scope_name(*event.required) : StringView("?");
            if (event.kind == ReportKind::Fault) {
                out += ", contained by ";
                out += event.contained_by;
            } else {
                out += ", aborting: ";
                out += event.note;
            }
        }

        append_stack(out, event);
        out += '\n';
        return out;
    }

    SinkRegistration& SinkRegistration::operator=(SinkRegistration&& other) noexcept {
        if (this != &other) {
            reset();
            m_sink = std::move(other.m_sink);
        }
        return *this;
    }

    void SinkRegistration::reset() noexcept {
        if (!m_sink)
            return;

        {
            const std::lock_guard lock(g_sinks_mutex);
            const auto entry = std::find_if(g_sinks.begin(), g_sinks.end(), [this](const auto& candidate) {
                return !candidate.owner_before(m_sink) && !m_sink.owner_before(candidate);
            });
            if (entry != g_sinks.end())
                g_sinks.erase(entry);
        }
        m_sink.reset();
    }

    SinkRegistration add_report_sink(std::shared_ptr<ReportSink> sink) {
        if (!sink)
            return SinkRegistration();

        auto* target = sink.get();
        auto lease = std::make_shared<SinkLease>(SinkLease{std::move(sink)});
        std::shared_ptr<ReportSink> token(std::move(lease), target);
        {
            const std::lock_guard lock(g_sinks_mutex);
            g_sinks.push_back(token);
        }
        return SinkRegistration(std::move(token));
    }
}

namespace brasa::err::detail {
    void dispatch(const ReportEvent& event) noexcept {
        if (t_dispatching) {
            write_stderr(describe(event));
            return;
        }

        std::vector<std::shared_ptr<ReportSink>> sinks;
        {
            const std::lock_guard lock(g_sinks_mutex);
            sinks = g_sinks;
        }
        if (sinks.empty()) {
            write_stderr(describe(event));
            return;
        }

        t_dispatching = true;
        for (const auto& sink : sinks)
            sink->write(event);

        t_dispatching = false;
    }

    Optional<Resolution> begin_report(std::uint64_t domain, std::uint32_t code, Origin site) noexcept {
        contaminate_frames();
        const PolicyQuery query{.domain = domain, .code = code, .site = site};
        const Resolution resolution = resolve(query);
        if (!resolution.report && !resolution.debug_break)
            return none;

        return resolution;
    }

    void emit_report(ErrorView error, const Resolution& resolution) {
        if (resolution.report) {
            const String context = context_path();
            ReportEvent event;
            event.kind = ReportKind::Report;
            event.error = error;
            event.context = context;
            event.site = error.origin();
            event.thread = std::this_thread::get_id();
            event.frames = error.raw_frames();
            dispatch(event);
        }
        if (resolution.debug_break)
            break_if_debugger_attached();
    }

    StringView scope_name(ContainmentScope scope) noexcept {
        switch (scope) {
            case ContainmentScope::Unit:
                return "Unit";
            case ContainmentScope::Domain:
                return "Domain";
            case ContainmentScope::Process:
                return "Process";
        }
        return "?";
    }

    StringView frame_name(const ContextFrame& frame) noexcept {
        return frame.name.empty() ? StringView("<unnamed>") : frame.name;
    }

    void write_stderr(StringView text) noexcept {
        // One write per report, so reports from different threads do not interleave line by line.
        std::fwrite(text.data(), 1, text.size(), stderr);
        std::fflush(stderr);
    }
}
