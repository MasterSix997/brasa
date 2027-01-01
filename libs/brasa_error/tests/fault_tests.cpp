#include <gtest/gtest.h>

#include "error_domains.hpp"

#include <brasa_error/fault.hpp>

#include <string>

using namespace brasa;
using namespace brasa::err::testing;

TEST(Fault, MinScope_DefaultsToKind) {
    EXPECT_EQ(err::Fault(err::FaultKind::Precondition, err::fail(ParseCode::invalid)).min_scope(), err::ContainmentScope::Unit);
    EXPECT_EQ(err::Fault(err::FaultKind::Invariant, err::fail(ParseCode::invalid)).min_scope(), err::ContainmentScope::Domain);
    EXPECT_EQ(err::Fault(err::FaultKind::Panic, err::fail(ParseCode::invalid)).min_scope(), err::ContainmentScope::Process);
}

TEST(Fault, MinScope_NeverBelowKindDefault) {
    const err::Fault fault(err::FaultKind::Integrity, err::fail(ParseCode::invalid), err::ContainmentScope::Unit);

    EXPECT_EQ(fault.min_scope(), err::ContainmentScope::Process);
}

TEST(Fault, Escalate_OnlyRaisesScope) {
    err::Fault fault(err::FaultKind::Raised, err::fail(ParseCode::invalid));

    fault.escalate(err::ContainmentScope::Domain);
    EXPECT_EQ(fault.min_scope(), err::ContainmentScope::Domain);
    fault.escalate(err::ContainmentScope::Unit);
    EXPECT_EQ(fault.min_scope(), err::ContainmentScope::Domain);
}

TEST(Fault, Construction_KeepsErrorAndRaiseSite) {
    const auto line = std::source_location::current().line() + 1;
    const err::Fault fault(err::FaultKind::Raised, err::fail(ParseCode::invalid, "bad header"));

    EXPECT_EQ(fault.kind(), err::FaultKind::Raised);
    EXPECT_EQ(fault.raised_at().line(), line);
    EXPECT_EQ(fault.error().as<ParseCode>(), ParseCode::invalid);
    EXPECT_EQ(fault.error().message(), "bad header");
}

TEST(Fault, Construction_CapturesFramesInEveryProfile) {
    const err::Fault fault(err::FaultKind::Raised, err::fail(ParseCode::invalid));

    EXPECT_FALSE(fault.raw_frames().empty());
}

TEST(Fault, IntoError_KeepsFaultErrorAsCause) {
    err::Fault fault(err::FaultKind::Precondition, err::fail(ParseCode::invalid));

    const err::Error<err::FaultKind> error = std::move(fault).into_error();

    EXPECT_EQ(error.code(), static_cast<std::uint32_t>(err::FaultKind::Precondition));
    EXPECT_EQ(error.code_name(), "Precondition");
    ASSERT_TRUE(error.has_cause());
    EXPECT_EQ(error.cause_domain(), err::domain_id<ParseCode>());
}

TEST(Fault, Describe_StartsWithKindAndIndentsError) {
    auto error = err::fail(ParseCode::invalid, "bad header").with("path", "a.txt");
    const err::Fault fault(err::FaultKind::Raised, std::move(error));

    const std::string text = err::describe(fault).c_str();

    EXPECT_TRUE(text.starts_with("[fault] Raised at ")) << text;
    EXPECT_NE(text.find("\n  ParseCode::invalid: bad header\n    path: a.txt\n    at "), std::string::npos) << text;
}

TEST(Fault, Feature_ReportsAvailability) {
    EXPECT_TRUE(err::has_faults());
    EXPECT_TRUE(err::fault_containment_available());
}

TEST(Context, Path_JoinsOpenScopesOutermostFirst) {
    EXPECT_EQ(err::context_path(), "");
    err::ContextScope app("App");
    {
        err::ContextScope editor("Editor");
        EXPECT_EQ(err::context_path(), "App > Editor");
    }
    EXPECT_EQ(err::context_path(), "App");
}
