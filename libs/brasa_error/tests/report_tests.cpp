#include <gtest/gtest.h>

#include "error_domains.hpp"
#include "fault_fixtures.hpp"

#include <format>
#include <memory>
#include <string>
#include <vector>

using namespace brasa;
using namespace brasa::err::testing;

namespace {
    int g_format_calls = 0;

    struct CountsFormatting {};

    class StackSink final : public err::ReportSink {
    public:
        void write(const err::ReportEvent& event) noexcept override {
            first = &event.stack();
            second = &event.stack();
        }

        const stacktrace::StackTrace* first = nullptr;
        const stacktrace::StackTrace* second = nullptr;
    };

    class ReportingSink final : public err::ReportSink {
    public:
        void write(const err::ReportEvent& event) noexcept override {
            ++writes;
            if (event.kind == err::ReportKind::Report)
                err::report(ParseCode::invalid, "from inside a sink");
        }

        int writes = 0;
    };
}

template<>
struct std::formatter<CountsFormatting, char> : std::formatter<std::string_view, char> {
    auto format(CountsFormatting, std::format_context& context) const {
        ++g_format_calls;
        return std::formatter<std::string_view, char>::format("counted", context);
    }
};

TEST(Report, Report_GoesToSinkAndContinues) {
    const RecordReports reports;
    bool continued = false;

    [[maybe_unused]] const auto outcome = err::execution_unit({.name = "Loader"}, [&] {
        err::report(ParseCode::invalid, "line {}", 3);
        continued = true;
    });

    EXPECT_TRUE(continued);
    ASSERT_EQ(reports.events().size(), 1u);
    EXPECT_EQ(reports.events()[0].kind, err::ReportKind::Report);
    EXPECT_EQ(reports.events()[0].message, "line 3");
    EXPECT_EQ(reports.events()[0].code_name, "invalid");
    EXPECT_EQ(reports.events()[0].context, "Loader");
    EXPECT_FALSE(reports.events()[0].fault.has_value());
}

TEST(Report, ReportOfError_LeavesErrorUsable) {
    const RecordReports reports;
    const auto error = err::fail(ParseCode::invalid, "bad header");

    err::report(error);

    EXPECT_EQ(error.message(), "bad header");
    ASSERT_EQ(reports.events().size(), 1u);
    EXPECT_EQ(reports.events()[0].message, "bad header");
}

TEST(Report, SilencedReport_DoesNotFormat) {
    const RecordReports reports;
    const FixedPolicy silent({.report = false});
    g_format_calls = 0;

    [[maybe_unused]] const auto quiet = err::execution_unit({.name = "Quiet", .policy = &silent}, [] {
        err::report(ParseCode::invalid, "{}", CountsFormatting{});
    });
    EXPECT_EQ(g_format_calls, 0);
    EXPECT_TRUE(reports.events().empty());

    err::report(ParseCode::invalid, "{}", CountsFormatting{});
    EXPECT_EQ(g_format_calls, 1);
}

TEST(Report, Contamination_CountsReportsAndFaultsInside) {
    const RecordReports reports;

    const auto outer = err::execution_unit({.name = "Outer"}, [] {
        err::report(ParseCode::invalid);
        [[maybe_unused]] const auto inner = err::execution_unit({.name = "Inner"}, [] { err::raise(ParseCode::invalid); });
    });
    const auto clean = err::execution_unit({.name = "Clean"}, [] {});

    EXPECT_FALSE(outer.faulted());
    EXPECT_EQ(outer.contamination(), 2u);
    EXPECT_FALSE(clean.contaminated());
}

TEST(Report, SilencedReport_StillContaminates) {
    const FixedPolicy silent({.report = false});

    const auto outcome = err::execution_unit({.name = "Quiet", .policy = &silent}, [] { err::report(ParseCode::invalid); });

    EXPECT_TRUE(outcome.contaminated());
}

TEST(Report, Stack_IsResolvedOncePerEvent) {
    const auto sink = std::make_shared<StackSink>();
    const err::SinkRegistration registration = err::add_report_sink(sink);

    err::report(err::fail(ParseCode::invalid));

    ASSERT_NE(sink->first, nullptr);
    EXPECT_EQ(sink->first, sink->second);
}

TEST(Report, ReportFromInsideSink_GoesToStderr) {
    const auto sink = std::make_shared<ReportingSink>();
    const err::SinkRegistration registration = err::add_report_sink(sink);

    ::testing::internal::CaptureStderr();
    err::report(ParseCode::invalid, "outer");
    const std::string text = ::testing::internal::GetCapturedStderr();

    EXPECT_EQ(sink->writes, 1);
    EXPECT_NE(text.find("[report] at "), std::string::npos) << text;
    EXPECT_NE(text.find("from inside a sink"), std::string::npos) << text;
}

TEST(Report, ResetRegistration_StopsDelivery) {
    const auto sink = std::make_shared<RecordingSink>();
    err::SinkRegistration registration = err::add_report_sink(sink);

    err::report(ParseCode::invalid);
    registration.reset();
    ::testing::internal::CaptureStderr();
    err::report(ParseCode::invalid);
    const std::string text = ::testing::internal::GetCapturedStderr();

    EXPECT_EQ(sink->events.size(), 1u);
    EXPECT_TRUE(text.starts_with("[report] at ")) << text;
}

TEST(Report, FaultAndSwallowedEvents_ReachSinks) {
    const RecordReports reports;

    [[maybe_unused]] const auto outcome = err::execution_unit({.name = "Loader"}, [] {
        try {
            err::raise(ParseCode::invalid);
        } catch (...) {
        }
    });

    ASSERT_EQ(reports.events().size(), 2u);
    EXPECT_EQ(reports.events()[0].kind, err::ReportKind::Fault);
    EXPECT_EQ(reports.events()[0].contained_by, "Loader");
    EXPECT_EQ(reports.events()[1].kind, err::ReportKind::Swallowed);
    EXPECT_NE(reports.events()[1].note.find("noticed when unit Loader returned"), std::string::npos);
}

TEST(Report, Describe_ListsContextResolutionAndStack) {
    const auto error = err::fail(ParseCode::invalid, "bad header");
    err::ReportEvent event;
    event.kind = err::ReportKind::Abort;
    event.error = error.view();
    event.fault = err::FaultKind::Invariant;
    event.required = err::ContainmentScope::Process;
    event.note = "Process faults are never contained";
    event.context = "App > Editor";
    const std::uintptr_t frames[] = {0x1234};
    event.frames = frames;

    const std::string text = err::describe(event).c_str();

    EXPECT_TRUE(text.starts_with("[fault] Invariant at ")) << text;
    EXPECT_NE(text.find("\n  ParseCode::invalid: bad header\n"), std::string::npos) << text;
    EXPECT_NE(
        text.find("\n  context: App > Editor\n  resolution: required Process, aborting: Process faults are never contained\n"),
        std::string::npos
    ) << text;
    EXPECT_NE(text.find("\n  stack:\n    #0 "), std::string::npos) << text;
}

TEST(Report, DuplicateRegistrations_ResetOnlyOneEntry) {
    const auto sink = std::make_shared<RecordingSink>();
    auto first = err::add_report_sink(sink);
    const auto second = err::add_report_sink(sink);
    err::report(ParseCode::invalid);
    ASSERT_EQ(sink->events.size(), 2u);

    first.reset();
    err::report(ParseCode::invalid);

    EXPECT_EQ(sink->events.size(), 3u);
}

namespace {
    class OrderingSink final : public err::ReportSink {
    public:
        OrderingSink(std::vector<int>& order, int id)
            : m_order(order)
            , m_id(id) {}

        void write(const err::ReportEvent&) noexcept override { m_order.push_back(m_id); }

    private:
        std::vector<int>& m_order;
        int m_id;
    };
}

TEST(Report, DuplicateRegistrations_ResetPreservesOtherEntriesOrder) {
    std::vector<int> order;
    order.reserve(3);
    const auto a = std::make_shared<OrderingSink>(order, 1);
    const auto b = std::make_shared<OrderingSink>(order, 2);
    const auto first = err::add_report_sink(a);
    const auto middle = err::add_report_sink(b);
    auto last = err::add_report_sink(a);

    last.reset();
    err::report(ParseCode::invalid);

    ASSERT_EQ(order.size(), 2u);
    EXPECT_EQ(order[0], 1);
    EXPECT_EQ(order[1], 2);
}
