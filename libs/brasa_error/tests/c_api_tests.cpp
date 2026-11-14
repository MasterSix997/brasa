#include <gtest/gtest.h>

#include <brasa_error/c/bridge.hpp>

#include "c_api_producer.h"
#include "error_domains.hpp"

#if defined(BRASA_ERROR_FAULT)
#include "fault_fixtures.hpp"
#endif

#include <array>
#include <cstddef>
#include <cstring>
#include <memory>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

using namespace brasa;
using namespace brasa::err::testing;

extern "C" brasa_error brasa_error_test_c_try(bool fail, int* calls, int* out);
extern "C" brasa_error brasa_error_test_c_relocate(brasa_error error);

static_assert(std::is_trivially_copyable_v<brasa_error>);
static_assert(sizeof(void*) != 8 || sizeof(brasa_error) == 40);
static_assert(std::is_same_v<decltype(brasa_error::opaque), void*[5]>);
static_assert(offsetof(brasa_error_data, code) == sizeof(void*));
static_assert(offsetof(brasa_error, data) == 0);
static_assert(std::is_trivially_destructible_v<brasa_error>);

namespace {
    std::string_view text(brasa_str value) {
        return value.size ? std::string_view(value.data, value.size) : std::string_view{};
    }

    struct OwnedError {
        brasa_error value;

        explicit OwnedError(brasa_error error = {})
            : value(error) {}
        ~OwnedError() { brasa_error_reset(&value); }

        OwnedError(const OwnedError&) = delete;
        OwnedError& operator=(const OwnedError&) = delete;
    };
}

TEST(CApi, AbiVersion_MatchesHeader) {
    EXPECT_EQ(brasa_error_c_abi_version(), BRASA_ERROR_C_ABI_VERSION);
}

TEST(CApi, ZeroInitializedError_ReadsAsSuccess) {
    const OwnedError error;
    const auto origin = brasa_error_origin_of(&error.value);
    const auto field = brasa_error_field_at(&error.value, 99);
    std::size_t count = 99;

    const auto* frames = brasa_error_frames(&error.value, &count);

    EXPECT_FALSE(brasa_error_failed(&error.value));
    EXPECT_EQ(brasa_error_domain(&error.value), 0u);
    EXPECT_EQ(brasa_error_code(&error.value), 0u);
    EXPECT_EQ(brasa_error_domain_name(&error.value).data, nullptr);
    EXPECT_EQ(brasa_error_code_name(&error.value).data, nullptr);
    EXPECT_EQ(brasa_error_message(&error.value).data, nullptr);

    EXPECT_EQ(origin.file, nullptr);
    EXPECT_EQ(origin.function, nullptr);
    EXPECT_EQ(origin.line, 0u);

    EXPECT_EQ(brasa_error_field_count(&error.value), 0u);
    EXPECT_EQ(field.key.data, nullptr);
    EXPECT_EQ(field.value.size, 0u);
    EXPECT_EQ(brasa_error_cause(&error.value), nullptr);
    EXPECT_EQ(frames, nullptr);
    EXPECT_EQ(count, 0u);
}

TEST(CApi, ZeroInitializedError_DescribesAsEmptyText) {
    const OwnedError error;
    char buffer = 'x';

    const auto written = brasa_error_describe(&error.value, &buffer, 1);
    const auto measured = brasa_error_describe(&error.value, nullptr, 0);

    EXPECT_EQ(written, 0u);
    EXPECT_EQ(measured, 0u);
    EXPECT_EQ(buffer, '\0');
}

TEST(CApi, ZeroInitializedError_TakeReturnsSuccess) {
    OwnedError source;

    const OwnedError taken(brasa_error_take(&source.value));

    EXPECT_FALSE(brasa_error_failed(&source.value));
    EXPECT_FALSE(brasa_error_failed(&taken.value));
}

TEST(CApi, View_ReadsSuccessAsEmpty) {
    const OwnedError error;

    const auto view = err::c::view(error.value);

    EXPECT_EQ(view.domain(), 0u);
    EXPECT_TRUE(view.message().empty());
}

TEST(CApi, Release_PreservesIdentity) {
    auto original = err::fail(ParseCode::invalid);

    const OwnedError error(err::c::release(std::move(original)));

    EXPECT_TRUE(brasa_error_failed(&error.value));
    EXPECT_EQ(brasa_error_domain(&error.value), err::domain_id<ParseCode>());
    EXPECT_EQ(text(brasa_error_domain_name(&error.value)), "ParseCode");
    EXPECT_EQ(brasa_error_code(&error.value), 7u);
    EXPECT_EQ(text(brasa_error_code_name(&error.value)), "invalid");
}

TEST(CApi, Release_PreservesOrigin) {
    const auto site = std::source_location::current();
    auto original = err::fail(ParseCode::invalid, site);

    const OwnedError error(err::c::release(std::move(original)));
    const auto origin = brasa_error_origin_of(&error.value);

    EXPECT_STREQ(origin.file, site.file_name());
    EXPECT_STREQ(origin.function, site.function_name());
    EXPECT_EQ(origin.line, site.line());
}

TEST(CApi, Release_PreservesMessageBytes) {
    const std::string_view message("bad\0header", 10);
    auto original = err::fail(ParseCode::invalid).set_message(std::string(message));

    const OwnedError error(err::c::release(std::move(original)));

    EXPECT_EQ(text(brasa_error_message(&error.value)), message);
}

TEST(CApi, Release_KeepsFieldOrderAndDuplicateKeys) {
    auto original = err::fail(ParseCode::invalid);
    original.add_field("path", "save.dat");
    original.add_field("path", "second");

    const OwnedError error(err::c::release(std::move(original)));

    ASSERT_EQ(brasa_error_field_count(&error.value), 2u);

    const auto first = brasa_error_field_at(&error.value, 0);
    const auto second = brasa_error_field_at(&error.value, 1);

    EXPECT_EQ(text(first.key), "path");
    EXPECT_EQ(text(first.value), "save.dat");
    EXPECT_EQ(text(second.key), "path");
    EXPECT_EQ(text(second.value), "second");
}

TEST(CApi, Release_PreservesFrames) {
    auto original = err::fail(ParseCode::invalid);
    const auto frames = original.raw_frames();
    const auto expected_count = frames.size();
    const auto* expected_data = frames.empty() ? nullptr : frames.data();

    const OwnedError error(err::c::release(std::move(original)));
    std::size_t count = 0;
    const auto* raw = brasa_error_frames(&error.value, &count);

    EXPECT_EQ(count, expected_count);
    EXPECT_EQ(raw, expected_data);
}

TEST(CApi, Release_PreservesCauseChain) {
    auto original = err::fail(ParseCode::invalid);
    original.set_cause(err::fail(FileCode::missing).set_cause(err::fail(ParseCode::invalid)));

    const OwnedError error(err::c::release(std::move(original)));
    const auto* cause = brasa_error_cause(&error.value);

    ASSERT_NE(cause, nullptr);
    EXPECT_EQ(brasa_error_domain(cause), err::domain_id<FileCode>());
    EXPECT_EQ(brasa_error_code(cause), 0xfedcba98u);
    EXPECT_EQ(brasa_error_code_name(cause).size, 0u);

    const auto* inner = brasa_error_cause(cause);

    ASSERT_NE(inner, nullptr);
    EXPECT_EQ(brasa_error_domain(inner), err::domain_id<ParseCode>());
    EXPECT_EQ(brasa_error_cause(inner), nullptr);
}

TEST(CApi, View_BorrowsCauseChain) {
    auto original = err::fail(ParseCode::invalid);
    original.set_cause(err::fail(FileCode::missing));
    const OwnedError error(err::c::release(std::move(original)));

    const auto cause = err::c::view(error.value).cause();

    ASSERT_TRUE(cause.has_value());
    EXPECT_EQ(cause->domain(), brasa_error_domain(brasa_error_cause(&error.value)));
}

TEST(CApi, Describe_MeasuresTextWithoutBuffer) {
    const OwnedError error(err::c::release(err::fail(ParseCode::invalid).set_message("bad header")));
    const auto expected = err::describe(err::c::view(error.value));

    const auto measured = brasa_error_describe(&error.value, nullptr, 0);

    EXPECT_EQ(measured, expected.size());
}

TEST(CApi, Describe_WritesFullText) {
    const OwnedError error(err::c::release(err::fail(ParseCode::invalid).set_message("bad header")));
    const auto expected = err::describe(err::c::view(error.value));
    std::string buffer(expected.size() + 1, 'x');

    const auto written = brasa_error_describe(&error.value, buffer.data(), buffer.size());

    EXPECT_EQ(written, expected.size());
    EXPECT_EQ(std::string_view(buffer.data()), expected);
}

TEST(CApi, Describe_TruncatesAndReturnsFullLength) {
    const OwnedError error(err::c::release(err::fail(ParseCode::invalid).set_message("bad header")));
    const auto expected = err::describe(err::c::view(error.value));
    std::array<char, 8> buffer{};

    const auto written = brasa_error_describe(&error.value, buffer.data(), buffer.size());

    EXPECT_EQ(written, expected.size());
    EXPECT_EQ(std::string_view(buffer.data()), std::string_view(expected).substr(0, buffer.size() - 1));
}

TEST(CApi, Describe_WritesOnlyTerminatorToSingleByteBuffer) {
    const OwnedError error(err::c::release(err::fail(ParseCode::invalid).set_message("bad header")));
    const auto expected = err::describe(err::c::view(error.value));
    char buffer = 'x';

    const auto written = brasa_error_describe(&error.value, &buffer, 1);

    EXPECT_EQ(written, expected.size());
    EXPECT_EQ(buffer, '\0');
}

TEST(CApi, Take_TransfersPayloadAndClearsSource) {
    OwnedError source(err::c::release(err::fail(ParseCode::invalid).set_message(std::string(256, 'x'))));
    const auto* message = brasa_error_message(&source.value).data;
    const brasa_error zero{};

    const OwnedError taken(brasa_error_take(&source.value));

    EXPECT_EQ(std::memcmp(&source.value, &zero, sizeof(zero)), 0);
    EXPECT_EQ(brasa_error_message(&taken.value).data, message);
}

TEST(CApi, ByteRelocation_PreservesPayloadOwnership) {
    OwnedError source(err::c::release(err::fail(ParseCode::invalid).set_message(std::string(256, 'x'))));
    const auto* message = brasa_error_message(&source.value).data;
    OwnedError relocated;

    // SAFETY: ownership transfers with the bytes and the old copy is abandoned without resetting its payload.
    std::memcpy(&relocated.value, &source.value, sizeof(brasa_error));
    source.value = {};

    EXPECT_EQ(brasa_error_message(&relocated.value).data, message);
}

TEST(CApi, Reset_ClearsStorageAndCanBeRepeated) {
    OwnedError error(err::c::release(err::fail(ParseCode::invalid).set_message(std::string(256, 'x'))));
    const brasa_error zero{};

    brasa_error_reset(&error.value);

    EXPECT_EQ(std::memcmp(&error.value, &zero, sizeof(zero)), 0);

    brasa_error_reset(&error.value);

    EXPECT_EQ(std::memcmp(&error.value, &zero, sizeof(zero)), 0);
}

TEST(CApi, FromStatus_ReturnsSuccess) {
    err::Status<ParseCode> status;

    const OwnedError error(err::c::from_status(std::move(status)));

    EXPECT_FALSE(brasa_error_failed(&error.value));
}

TEST(CApi, FromStatus_PreservesFailure) {
    err::Status<ParseCode> status(err::fail(ParseCode::invalid));

    const OwnedError error(err::c::from_status(std::move(status)));

    EXPECT_EQ(brasa_error_code(&error.value), 7u);
}

TEST(CApi, FromResult_WritesMovedValueOnSuccess) {
    err::Result<std::unique_ptr<int>, ParseCode> result(std::in_place, std::make_unique<int>(42));
    int out = -1;
    const auto write = [&](std::unique_ptr<int> value) { out = *value; };

    const OwnedError error(err::c::from_result(std::move(result), write));

    EXPECT_FALSE(brasa_error_failed(&error.value));
    EXPECT_EQ(out, 42);
}

TEST(CApi, FromResult_LeavesOutputUntouchedOnFailure) {
    err::Result<int, ParseCode> result(err::fail(ParseCode::invalid));
    int out = 42;
    const auto write = [&](int) { out = 0; };

    const OwnedError error(err::c::from_result(std::move(result), write));

    EXPECT_TRUE(brasa_error_failed(&error.value));
    EXPECT_EQ(out, 42);
}

TEST(CApi, C11Try_PropagatesFailureWithoutWritingOutput) {
    int calls = 0;
    int out = -1;

    const OwnedError error(brasa_error_test_c_try(true, &calls, &out));

    EXPECT_EQ(calls, 1);
    EXPECT_EQ(out, -1);
    EXPECT_EQ(brasa_error_domain(&error.value), BRASA_ERROR_TEST_DOMAIN);
}

TEST(CApi, C11Try_WritesOutputOnSuccess) {
    int calls = 0;
    int out = -1;

    const OwnedError error(brasa_error_test_c_try(false, &calls, &out));

    EXPECT_EQ(calls, 1);
    EXPECT_EQ(out, 42);
    EXPECT_FALSE(brasa_error_failed(&error.value));
}

TEST(CApi, ProducerDll_SharesPayloadAndDomainWithConsumer) {
    const OwnedError error(brasa_error_test_produce());

    EXPECT_EQ(brasa_error_domain(&error.value), BRASA_ERROR_TEST_DOMAIN);
    EXPECT_EQ(text(brasa_error_domain_name(&error.value)), "Producer");
    EXPECT_EQ(text(brasa_error_code_name(&error.value)), "Failed");
    EXPECT_EQ(text(brasa_error_message(&error.value)), std::string(256, 'p'));
    ASSERT_GE(brasa_error_field_count(&error.value), 1u);
    EXPECT_EQ(text(brasa_error_field_at(&error.value, 0).value), "producer");

    const auto* cause = brasa_error_cause(&error.value);

    ASSERT_NE(cause, nullptr);
    EXPECT_EQ(text(brasa_error_message(cause)), std::string(256, 'c'));
}

TEST(CApiDeathTest, OutOfRangeField_TerminatesAtNoexceptBoundary) {
    EXPECT_DEATH(
        {
            const OwnedError error(err::c::release(err::fail(ParseCode::invalid)));
            (void)brasa_error_field_at(&error.value, 0);
        },
        ""
    );
}

#if defined(BRASA_ERROR_FAULT)
static_assert(err::c::exported_domain_id<err::FaultKind>() == BRASA_ERROR_FAULT_KIND_DOMAIN);
static_assert(err::c::exported_domain_id<err::FaultCode>() == BRASA_ERROR_FAULT_CODE_DOMAIN);
static_assert(err::c::exported_domain_id<err::AssertCode>() == BRASA_ERROR_ASSERT_CODE_DOMAIN);
static_assert(static_cast<unsigned>(err::FaultKind::Precondition) == BRASA_ERROR_FAULT_PRECONDITION);
static_assert(static_cast<unsigned>(err::FaultKind::Postcondition) == BRASA_ERROR_FAULT_POSTCONDITION);
static_assert(static_cast<unsigned>(err::FaultKind::Invariant) == BRASA_ERROR_FAULT_INVARIANT);
static_assert(static_cast<unsigned>(err::FaultKind::Unreachable) == BRASA_ERROR_FAULT_UNREACHABLE);
static_assert(static_cast<unsigned>(err::FaultKind::DebugCheck) == BRASA_ERROR_FAULT_DEBUG_CHECK);
static_assert(static_cast<unsigned>(err::FaultKind::Integrity) == BRASA_ERROR_FAULT_INTEGRITY);
static_assert(static_cast<unsigned>(err::FaultKind::UnhandledError) == BRASA_ERROR_FAULT_UNHANDLED_ERROR);
static_assert(static_cast<unsigned>(err::FaultKind::Raised) == BRASA_ERROR_FAULT_RAISED);
static_assert(static_cast<unsigned>(err::FaultKind::Panic) == BRASA_ERROR_FAULT_PANIC);
static_assert(static_cast<unsigned>(err::FaultCode::Panic) == BRASA_ERROR_FAULT_CODE_PANIC);
static_assert(static_cast<unsigned>(err::AssertCode::Failed) == BRASA_ERROR_ASSERT_FAILED);
static_assert(static_cast<unsigned>(err::AssertCode::Unreachable) == BRASA_ERROR_ASSERT_UNREACHABLE);

TEST(CApi, ProducerDll_SharesFaultContextWithConsumer) {
    err::ContextScope context("Consumer");

    const OwnedError error(brasa_error_test_produce());

    ASSERT_EQ(brasa_error_field_count(&error.value), 2u);
    EXPECT_EQ(text(brasa_error_field_at(&error.value, 1).value), "Consumer");
}

TEST(CApi, ProducerDll_RaisedFaultUnwindsIntoConsumerUnit) {
    struct CountDestruction {
        int* count;
        ~CountDestruction() { ++*count; }
    };

    const RecordReports reports;
    const FixedPolicy policy({.required = err::ContainmentScope::Unit, .report = true, .debug_break = false});
    const auto original_context = err::context_path();
    int producer_destroyed = 0;
    int consumer_destroyed = 0;
    bool producer_after_raise = false;
    bool consumer_after_raise = false;

    const auto outcome = err::execution_unit({.name = "Consumer", .policy = &policy}, [&] {
        CountDestruction guard{&consumer_destroyed};
        brasa_error_test_raise(&producer_destroyed, &producer_after_raise);
        consumer_after_raise = true;
    });

    ASSERT_TRUE(outcome.faulted());
    ASSERT_NE(outcome.fault(), nullptr);
    EXPECT_EQ(outcome.fault()->kind(), err::FaultKind::Raised);
    EXPECT_EQ(outcome.fault()->error().domain(), BRASA_ERROR_TEST_DOMAIN);
    EXPECT_EQ(outcome.fault()->error().code(), 7u);
    EXPECT_EQ(outcome.fault()->error().message(), "producer fault");
    ASSERT_EQ(reports.events().size(), 1u);
    EXPECT_EQ(reports.events()[0].kind, err::ReportKind::Fault);
    EXPECT_EQ(reports.events()[0].fault, err::FaultKind::Raised);
    EXPECT_EQ(reports.events()[0].context, "Consumer > Producer");
    EXPECT_EQ(reports.events()[0].contained_by, "Consumer");
    EXPECT_EQ(outcome.contamination(), 1u);
    EXPECT_FALSE(producer_after_raise);
    EXPECT_FALSE(consumer_after_raise);
    EXPECT_EQ(producer_destroyed, 1);
    EXPECT_EQ(consumer_destroyed, 1);
    EXPECT_EQ(err::context_path(), original_context);
}

TEST(CApi, Guard_ContainsProducerFaultAndKeepsCause) {
    const FixedPolicy quiet({.report = false, .debug_break = false});
    int destroyed = 0;
    bool after_raise = false;

    const OwnedError error(err::c::guard({.name = "Consumer", .policy = &quiet}, [&] {
        brasa_error_test_raise(&destroyed, &after_raise);
    }));

    EXPECT_EQ(brasa_error_domain(&error.value), BRASA_ERROR_FAULT_KIND_DOMAIN);
    EXPECT_EQ(brasa_error_code(&error.value), BRASA_ERROR_FAULT_RAISED);
    const auto* cause = brasa_error_cause(&error.value);
    ASSERT_NE(cause, nullptr);
    EXPECT_EQ(brasa_error_domain(cause), BRASA_ERROR_TEST_DOMAIN);
    EXPECT_EQ(brasa_error_code(cause), 7u);
    EXPECT_EQ(text(brasa_error_message(cause)), "producer fault");
    EXPECT_EQ(destroyed, 1);
    EXPECT_FALSE(after_raise);
}

TEST(CApi, Guard_ContainsAssertAndKeepsCause) {
    const err::testing::FixedPolicy quiet({.report = false});
    const auto body = [] { ERR_ASSERT_PRECONDITION(false); };

    const OwnedError error(err::c::guard({.name = "C boundary", .policy = &quiet}, body));

    EXPECT_EQ(brasa_error_domain(&error.value), BRASA_ERROR_FAULT_KIND_DOMAIN);
    EXPECT_EQ(brasa_error_code(&error.value), BRASA_ERROR_FAULT_PRECONDITION);

    const auto* cause = brasa_error_cause(&error.value);

    ASSERT_NE(cause, nullptr);
    EXPECT_EQ(brasa_error_domain(cause), BRASA_ERROR_ASSERT_CODE_DOMAIN);
    EXPECT_EQ(brasa_error_code(cause), BRASA_ERROR_ASSERT_FAILED);
    ASSERT_EQ(brasa_error_field_count(cause), 1u);
    EXPECT_EQ(text(brasa_error_field_at(cause, 0).value), "false");
}

TEST(CApi, Guard_ReturnsSuccessWhenBodyCompletes) {
    const OwnedError error(err::c::guard({.name = "C boundary"}, [] {}));

    EXPECT_FALSE(brasa_error_failed(&error.value));
}
#endif

TEST(CApi, C11Assignment_PreservesPayloadAndCauseOwnership) {
    auto original = err::fail(ParseCode::invalid).set_message(std::string(256, 'm'));
    original.set_cause(err::fail(FileCode::missing));
    OwnedError source(err::c::release(std::move(original)));
    const auto* message = brasa_error_message(&source.value).data;

    const OwnedError relocated(brasa_error_test_c_relocate(brasa_error_take(&source.value)));

    EXPECT_FALSE(brasa_error_failed(&source.value));
    EXPECT_EQ(brasa_error_message(&relocated.value).data, message);
    const auto* cause = brasa_error_cause(&relocated.value);
    ASSERT_NE(cause, nullptr);
    EXPECT_EQ(brasa_error_domain(cause), err::domain_id<FileCode>());
}
