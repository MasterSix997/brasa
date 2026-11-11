#include <gtest/gtest.h>

#include "propagation_fixtures.hpp"

using namespace brasa;
using namespace brasa::err::testing;

namespace {
    err::Result<int, Both> extract(bool succeed) {
        ERR_TRY(const int loaded, load(succeed));
        return loaded * 2;
    }

    err::Status<Both> verify(bool succeed) {
        ERR_CHECK(touch(succeed));
        return err::ok();
    }

    err::Result<int, HighCode> extract_mapped(bool succeed) {
        ERR_TRY_MAP(const int loaded, HighCode::wrapped, load(succeed));
        return loaded;
    }

    err::Status<HighCode> verify_mapped(bool succeed) {
        ERR_CHECK_MAP(HighCode::wrapped, touch(succeed));
        return err::ok();
    }

    err::Result<int, Both> two_on_one_line() {
        ERR_TRY(const int first, load(true)); ERR_TRY(const int second, load(true));
        return first + second;
    }
}

TEST(Propagation, ErrTry_ExtractsValueOnSuccess) {
    auto extracted = extract(true);

    ASSERT_TRUE(extracted.has_value());
    EXPECT_EQ(extracted.value(), 14);
}

TEST(Propagation, ErrTry_WidensFailureOnPropagation) {
    auto propagated = extract(false);

    ASSERT_FALSE(propagated.has_value());
    EXPECT_EQ(propagated.error().domain(), err::domain_id<LowCode>());
    EXPECT_EQ(propagated.error().message(), "load failed");
    EXPECT_FALSE(propagated.error().has_cause());
}

TEST(Propagation, ErrCheck_ContinuesOnSuccess) {
    EXPECT_TRUE(verify(true).has_value());
}

TEST(Propagation, ErrCheck_PropagatesSameFailure) {
    auto checked = verify(false);

    ASSERT_FALSE(checked.has_value());
    EXPECT_EQ(checked.error().domain(), err::domain_id<LowCode>());
}

TEST(Propagation, ErrTryMap_ExtractsValueOnSuccess) {
    EXPECT_TRUE(extract_mapped(true).has_value());
}

TEST(Propagation, ErrTryMap_TranslatesAndKeepsCause) {
    auto mapped = extract_mapped(false);

    ASSERT_FALSE(mapped.has_value());
    EXPECT_EQ(mapped.error().domain(), err::domain_id<HighCode>());
    EXPECT_EQ(mapped.error().code(), static_cast<unsigned>(HighCode::wrapped));
    ASSERT_TRUE(mapped.error().has_cause());
    EXPECT_EQ(mapped.error().cause_domain(), err::domain_id<LowCode>());
    EXPECT_EQ(mapped.error().cause_code(), static_cast<unsigned>(LowCode::broken));
    EXPECT_NE(mapped.error().origin().line, 0u);
}

TEST(Propagation, ErrCheckMap_TranslatesAndKeepsCause) {
    EXPECT_TRUE(verify_mapped(true).has_value());

    auto mapped_status = verify_mapped(false);
    ASSERT_FALSE(mapped_status.has_value());
    EXPECT_TRUE(mapped_status.error().has_cause());
}

TEST(Propagation, TwoMacrosOnOneLine_BothEvaluate) {
    auto pair = two_on_one_line();

    ASSERT_TRUE(pair.has_value());
    EXPECT_EQ(pair.value(), 14);
}

TEST(Propagation, ErrTry_EvaluatesSourceExactlyOnce) {
    int calls = 0;
    auto counted_load = [&](bool succeed) -> err::Result<int, LowCode> {
        ++calls;
        return load(succeed);
    };
    auto extract_counted = [&](bool succeed) -> err::Result<int, Both> {
        ERR_TRY(const int loaded, counted_load(succeed));
        return loaded;
    };

    EXPECT_TRUE(extract_counted(true).has_value());
    EXPECT_EQ(calls, 1);

    calls = 0;
    EXPECT_FALSE(extract_counted(false).has_value());
    EXPECT_EQ(calls, 1);
}
