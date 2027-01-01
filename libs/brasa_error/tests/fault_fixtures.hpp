#pragma once

#include <brasa_core/std_interop.hpp>
#include <brasa_error/fault.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace brasa::err::testing {
    struct RecordedEvent {
        ReportKind kind = ReportKind::Report;
        std::optional<FaultKind> fault;
        std::optional<ContainmentScope> required;
        std::string contained_by;
        std::string note;
        std::string context;
        std::string message;
        std::string code_name;
    };

    class RecordingSink final : public ReportSink {
    public:
        void write(const ReportEvent& event) noexcept override {
            RecordedEvent& recorded = events.emplace_back();
            recorded.kind = event.kind;
            if (event.fault)
                recorded.fault = *event.fault;

            if (event.required)
                recorded.required = *event.required;

            recorded.contained_by = to_std_string_view(event.contained_by);
            recorded.note = to_std_string_view(event.note);
            recorded.context = to_std_string_view(event.context);
            if (event.error) {
                recorded.message = to_std_string_view(event.error->message());
                recorded.code_name = to_std_string_view(event.error->code_name());
            }
        }

        std::vector<RecordedEvent> events;
    };

    /// @brief Records every event while alive, which also keeps them out of stderr.
    class RecordReports {
    public:
        RecordReports() : m_sink(std::make_shared<RecordingSink>()), m_registration(add_report_sink(m_sink)) {}

        [[nodiscard]] const std::vector<RecordedEvent>& events() const { return m_sink->events; }

    private:
        std::shared_ptr<RecordingSink> m_sink;
        SinkRegistration m_registration;
    };

    class FixedPolicy final : public FaultPolicy {
    public:
        explicit FixedPolicy(Resolution resolution) : m_resolution(resolution) {}

        [[nodiscard]] Resolution resolve(const PolicyQuery&) const noexcept override { return m_resolution; }

    private:
        Resolution m_resolution;
    };
}
