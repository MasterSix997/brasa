#include <gtest/gtest.h>

#include "error_domains.hpp"
#include "fault_fixtures.hpp"

#include <cstdint>
#include <optional>

using namespace brasa;
using namespace brasa::err::testing;

namespace {
    using Kind = err::FaultKind;
    using Scope = err::ContainmentScope;

    // How an engine would keep its own modes outside the library: an enum of its own and a policy that reads it.
    enum class EngineMode : std::uint8_t { EngineDevelopment, GameDevelopment, Editor, PlayInEditor, Shipping, DedicatedServer };

    class EngineModePolicy final : public err::FaultPolicy {
    public:
        explicit EngineModePolicy(EngineMode mode) : m_mode(mode) {}

        [[nodiscard]] err::Resolution resolve(const err::PolicyQuery& query) const noexcept override {
            err::Resolution resolution = err::default_resolution(query);
            if (!query.fault)
                return resolution;

            resolution.debug_break = m_mode != EngineMode::Shipping && m_mode != EngineMode::DedicatedServer;
            const Kind kind = *query.fault;
            const bool contract = kind == Kind::Postcondition || kind == Kind::Invariant || kind == Kind::Unreachable;
            if (m_mode == EngineMode::EngineDevelopment && contract)
                resolution.required = Scope::Process;

            if (m_mode == EngineMode::DedicatedServer && query.min_scope == Scope::Domain)
                resolution.required = Scope::Process;

            return resolution;
        }

    private:
        EngineMode m_mode;
    };

    err::PolicyQuery fault_query(Kind kind) {
        err::PolicyQuery query;
        query.fault = kind;
        query.min_scope = err::default_min_scope(kind);
        return query;
    }

    struct TableRow {
        EngineMode mode;
        Kind kind;
        Scope required;
        bool debug_break;
    };

    err::Fault invariant_fault() {
        return err::Fault(Kind::Invariant, err::fail(ParseCode::invalid));
    }
}

TEST(Policy, DefaultResolution_ContainsAtMinimumWithoutEscalating) {
    for (const Kind kind : {Kind::Precondition, Kind::Invariant, Kind::Unreachable, Kind::Integrity, Kind::Raised}) {
        const err::Resolution resolution = err::default_resolution(fault_query(kind));
        EXPECT_EQ(resolution.required, err::default_min_scope(kind));
        EXPECT_TRUE(resolution.report);
        EXPECT_TRUE(resolution.debug_break);
    }

    const err::Resolution report = err::default_resolution(err::PolicyQuery{});
    EXPECT_TRUE(report.report);
    EXPECT_FALSE(report.debug_break);
}

TEST(Policy, DefaultTable_MatchesEveryProfile) {
    using M = EngineMode;
    const TableRow rows[] = {
        {M::EngineDevelopment, Kind::Precondition, Scope::Unit, true},
        {M::EngineDevelopment, Kind::Postcondition, Scope::Process, true},
        {M::EngineDevelopment, Kind::Invariant, Scope::Process, true},
        {M::EngineDevelopment, Kind::Unreachable, Scope::Process, true},
        {M::EngineDevelopment, Kind::Raised, Scope::Unit, true},
        {M::GameDevelopment, Kind::Postcondition, Scope::Unit, true},
        {M::GameDevelopment, Kind::Invariant, Scope::Domain, true},
        {M::Editor, Kind::Invariant, Scope::Domain, true},
        {M::PlayInEditor, Kind::UnhandledError, Scope::Unit, true},
        {M::Shipping, Kind::Precondition, Scope::Unit, false},
        {M::Shipping, Kind::Invariant, Scope::Domain, false},
        {M::DedicatedServer, Kind::Precondition, Scope::Unit, false},
        {M::DedicatedServer, Kind::Invariant, Scope::Process, false},
        {M::DedicatedServer, Kind::Unreachable, Scope::Process, false},
        {M::Shipping, Kind::Integrity, Scope::Process, false},
        {M::GameDevelopment, Kind::Panic, Scope::Process, true},
    };

    for (const TableRow& row : rows) {
        const err::Resolution resolution = EngineModePolicy(row.mode).resolve(fault_query(row.kind));
        EXPECT_EQ(resolution.required, row.required) << static_cast<int>(row.mode) << " " << static_cast<int>(row.kind);
        EXPECT_EQ(resolution.debug_break, row.debug_break) << static_cast<int>(row.mode) << " " << static_cast<int>(row.kind);
        EXPECT_TRUE(resolution.report);
    }

    for (const M mode : {M::EngineDevelopment, M::GameDevelopment, M::Editor, M::PlayInEditor, M::Shipping, M::DedicatedServer}) {
        const err::Resolution report = EngineModePolicy(mode).resolve(err::PolicyQuery{});
        EXPECT_TRUE(report.report);
        EXPECT_FALSE(report.debug_break);
    }
}

TEST(Policy, ProcessPolicy_DecidesOutsideUnitsWithTheirOwn) {
    const RecordReports reports;
    const FixedPolicy silent({.report = false});
    const FixedPolicy loud({.report = true});

    err::set_process_policy(&silent);
    EXPECT_EQ(err::process_policy(), &silent);
    err::report(ParseCode::invalid);
    [[maybe_unused]] const auto outcome = err::execution_unit({.name = "Loud", .policy = &loud}, [] { err::report(ParseCode::invalid); });
    err::set_process_policy(nullptr);

    ASSERT_EQ(reports.events().size(), 1u);
    EXPECT_EQ(reports.events()[0].context, "Loud");
}

TEST(Policy, UnitPolicy_CanEscalateToOuterUnit) {
    const RecordReports reports;
    const FixedPolicy escalate({.required = Scope::Domain});

    const auto outer = err::execution_unit({.name = "Outer", .contains = Scope::Domain, .policy = &escalate}, [] {
        [[maybe_unused]] const auto inner = err::execution_unit({.name = "Inner"}, [] { err::raise(ParseCode::invalid); });
    });

    ASSERT_TRUE(outer.faulted());
    EXPECT_EQ(outer.fault()->min_scope(), Scope::Domain);
    ASSERT_EQ(reports.events().size(), 1u);
    EXPECT_EQ(reports.events()[0].contained_by, "Outer");
}

TEST(Policy, UnitPolicy_CannotGoBelowFaultMinimum) {
    const RecordReports reports;
    const FixedPolicy lenient({.required = Scope::Unit});

    const auto outer = err::execution_unit({.name = "Outer", .contains = Scope::Domain}, [&] {
        [[maybe_unused]] const auto inner =
            err::execution_unit({.name = "Inner", .policy = &lenient}, [] { err::raise(invariant_fault()); });
    });

    ASSERT_TRUE(outer.faulted());
    EXPECT_EQ(outer.fault()->min_scope(), Scope::Domain);
}

TEST(Policy, InnermostPolicy_Wins) {
    const RecordReports reports;
    const FixedPolicy silent({.report = false});
    const FixedPolicy loud({.report = true});

    [[maybe_unused]] const auto outcome = err::execution_unit({.name = "Outer", .policy = &silent}, [&] {
        [[maybe_unused]] const auto quiet = err::execution_unit({.name = "Quiet"}, [] { err::raise(ParseCode::invalid); });
        [[maybe_unused]] const auto noisy =
            err::execution_unit({.name = "Noisy", .policy = &loud}, [] { err::raise(ParseCode::invalid); });
    });

    ASSERT_EQ(reports.events().size(), 1u);
    EXPECT_EQ(reports.events()[0].contained_by, "Noisy");
}

TEST(Policy, ModeForPartOfProgram_IsUnitWithOwnPolicy) {
    const RecordReports reports;
    const EngineModePolicy editor(EngineMode::Editor);
    const EngineModePolicy server(EngineMode::DedicatedServer);

    const auto session = err::execution_unit({.name = "Editor", .contains = Scope::Domain, .policy = &editor}, [&] {
        const auto play = err::execution_unit({.name = "Play", .contains = Scope::Domain, .policy = &server}, [] {
            err::ContextScope scope("Tick");
            err::report(ParseCode::invalid);
        });
        EXPECT_FALSE(play.faulted());
        err::raise(invariant_fault());
    });

    ASSERT_TRUE(session.faulted());
    EXPECT_EQ(session.fault()->min_scope(), Scope::Domain);
    ASSERT_EQ(reports.events().size(), 2u);
    EXPECT_EQ(reports.events()[0].context, "Editor > Play > Tick");
    EXPECT_EQ(reports.events()[1].contained_by, "Editor");
}

TEST(Policy, FaultEvent_CarriesRequiredScope) {
    const RecordReports reports;

    [[maybe_unused]] const auto outcome =
        err::execution_unit({.name = "Play", .contains = Scope::Domain}, [] { err::raise(invariant_fault()); });

    ASSERT_EQ(reports.events().size(), 1u);
    EXPECT_EQ(reports.events()[0].kind, err::ReportKind::Fault);
    EXPECT_EQ(reports.events()[0].required, Scope::Domain);
    EXPECT_EQ(reports.events()[0].fault, Kind::Invariant);
}

TEST(PolicyDeathTest, EscalatingPolicy_AbortsEvenInDomainUnit) {
    const EngineModePolicy engine(EngineMode::EngineDevelopment);
    const err::UnitOptions options{.name = "Engine", .contains = Scope::Domain, .policy = &engine};

    EXPECT_DEATH(
        { [[maybe_unused]] auto outcome = err::execution_unit(options, [] { err::raise(invariant_fault()); }); },
        "required Process, aborting: Process faults are never contained");
}
