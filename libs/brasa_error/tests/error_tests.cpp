#include <gtest/gtest.h>

#include "error_domains.hpp"

#include <string>
#include <utility>

using namespace brasa;
using namespace brasa::err::testing;

TEST(Error, Fail_CarriesDomainCodeAndOrigin) {
    auto error = err::fail(FileCode::missing);

    EXPECT_EQ(error.domain(), err::domain_id<FileCode>());
    EXPECT_EQ(error.code(), static_cast<uint32_t>(FileCode::missing));
    EXPECT_NE(error.origin().line, 0u);
}

TEST(Error, SimpleFailure_MatchesOriginTraceProfile) {
    auto error = err::fail(FileCode::missing);

    EXPECT_EQ(error.has_details(), err::captures_origin_trace());
    EXPECT_EQ(error.raw_frames().empty(), !err::captures_origin_trace());
    EXPECT_TRUE(error.message().empty());
}

TEST(Error, SetMessageAndCause_ArePreserved) {
    constexpr auto message = "file absent";

    auto error = err::fail(FileCode::missing);
    error.set_message(message);
    error.set_cause(err::fail(ParseCode::invalid));

    EXPECT_TRUE(error.has_details());
    EXPECT_EQ(error.message(), message);
    ASSERT_TRUE(error.has_cause());
    EXPECT_EQ(error.cause_domain(), err::domain_id<ParseCode>());
}

TEST(Error, TextArguments_AreCopiedUnlessMoved) {
    brasa::String copied("copied");
    brasa::String moved("moved");
    const char* const moved_block = moved.data();

    auto error = err::fail(FileCode::missing).set_message(copied).add_field("copied", copied).add_field("moved", std::move(moved));

    EXPECT_EQ(copied, "copied");
    EXPECT_EQ(error.message(), "copied");
    EXPECT_NE(error.message().data(), copied.data());
    ASSERT_EQ(error.fields().size(), 2u);
    EXPECT_EQ(error.fields()[0].value, "copied");
    EXPECT_NE(error.fields()[0].value.data(), copied.data());
    EXPECT_EQ(error.fields()[1].value.data(), moved_block);
}

TEST(Error, Widening_PreservesPayloadAcrossDomains) {
    constexpr auto message = "file absent";

    auto original = err::fail(FileCode::missing);
    original.set_message(message);
    original.set_cause(err::fail(ParseCode::invalid));

    FileResult failed(std::move(original));
    AppResult widened(std::move(failed));

    ASSERT_FALSE(widened.has_value());
    EXPECT_EQ(widened.error().domain(), err::domain_id<FileCode>());
    EXPECT_EQ(widened.error().code(), static_cast<uint32_t>(FileCode::missing));
    EXPECT_EQ(widened.error().message(), message);
    EXPECT_TRUE(widened.error().has_cause());
}

TEST(Error, MoveAssignment_ReleasesPreviousPayloadAndKeepsSourceState) {
    auto target = err::fail(ParseCode::invalid).set_message(std::string(256, 't'));
    target.set_cause(err::fail(ParseCode::invalid).set_message(std::string(256, 'c')));

    auto source = err::fail(ParseCode::invalid).set_message(std::string(256, 's'));
    source.add_field("key", "value");
    const auto* payload = source.message().data();

    target = std::move(source);

    EXPECT_EQ(target.message().data(), payload);
    EXPECT_EQ(target.message(), std::string(256, 's'));
    EXPECT_FALSE(target.has_cause());
    EXPECT_EQ(source.code(), 7u);
    EXPECT_FALSE(source.has_details());

    const auto fields = target.fields();

    ASSERT_EQ(fields.size(), 1u);
    EXPECT_EQ(fields[0].value, "value");
}

TEST(Error, SelfMoveAssignment_KeepsPayload) {
    auto error = err::fail(ParseCode::invalid).set_message(std::string(256, 's'));
    const auto* payload = error.message().data();
    auto* self = &error;

    error = std::move(*self);

    EXPECT_EQ(error.message().data(), payload);
}
