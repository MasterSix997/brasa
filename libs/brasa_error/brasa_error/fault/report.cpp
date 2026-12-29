#include "report.hpp"

#include <brasa_stacktrace/resolver.hpp>
#include <brasa_error/fault/context.hpp>
#include <brasa_error/fault/detail/transport.hpp>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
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

        void append_number(std::string& out, std::uint64_t value) {
            char buffer[24];
            const auto converted = std::to_chars(buffer, buffer + sizeof(buffer), value);
            out.append(buffer, converted.ptr);
        }

        void append_site(std::string& out, Origin site) {
            const std::string_view function = site.function ? site.function : "";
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

        void append_kind(std::string& out, FaultKind kind) {
            out += domain_info<FaultKind>().code_name(static_cast<std::uint32_t>(kind));
        }

        void append_indented_error(std::string& out, ErrorView error) {
            const std::string text = describe(error);
            out += "\n  ";
            for (const char c : text) {
                out += c;
                if (c == '\n')
                    out += "  ";
            }
        }

        void append_stack(std::string& out, const ReportEvent& event) {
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

    std::string describe(const Fault& fault) {
        std::string out = "[fault] ";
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

    std::string describe(const ReportEvent& event) {
        std::string out;
        if (event.kind == ReportKind::Swallowed) {
            out = "[fault] swallowed ";
            if (event.fault)
                append_kind(out, *event.fault);

            out += " raised at ";
            append_site(out, event.site);
            out += "\n  ";
            out += event.note;
        } else {
            if (event.kind == ReportKind::Report) {
                out = "[report] at ";
            } else {
                out = "[fault] ";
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
            out += event.required ? detail::scope_name(*event.required) : std::string_view("?");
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

    std::optional<Resolution> begin_report(std::uint64_t domain, std::uint32_t code, Origin site) noexcept {
        contaminate_frames();
        const PolicyQuery query{.domain = domain, .code = code, .site = site};
        const Resolution resolution = resolve(query);
        if (!resolution.report && !resolution.debug_break)
            return std::nullopt;

        return resolution;
    }

    void emit_report(ErrorView error, const Resolution& resolution) {
        if (resolution.report) {
            const std::string context = context_path();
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

    std::string_view scope_name(ContainmentScope scope) noexcept {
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

    std::string_view frame_name(const ContextFrame& frame) noexcept {
        return frame.name.empty() ? std::string_view("<unnamed>") : frame.name;
    }

    void write_stderr(std::string_view text) noexcept {
        // One write per report, so reports from different threads do not interleave line by line.
        std::fwrite(text.data(), 1, text.size(), stderr);
        std::fflush(stderr);
    }
}
