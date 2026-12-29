#include <gtest/gtest.h>

#include "propagation_fixtures.hpp"

#include <functional>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>

using namespace brasa;
using namespace brasa::err::testing;

namespace {
    struct Item {
        int value;

        int read() const noexcept { return value; }

        int consume() && noexcept { return std::exchange(value, -1); }

        err::Result<int, LowCode> next() && { return value + 1; }
    };

    struct DerivedItem : Item {};

    struct IndirectItem {
        Item* item;

        Item& operator*() const noexcept { return *item; }
    };

#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
    struct DereferenceFailure {};

    struct ThrowingItem {
        Item& operator*() const { throw DereferenceFailure{}; }
    };
#endif

    struct Payload {
        std::unique_ptr<int> value;
    };

    union UnionItem {
        int value;
    };

    int twice(int value) {
        return value * 2;
    }

    short narrow(short value) noexcept {
        return value;
    }

    unsigned unsigned_value(unsigned value) noexcept {
        return value;
    }
}

TEST(Composition, Transform_MapsValueOnSuccess) {
    auto doubled = load(true).transform([](int value) { return value * 2; });
    static_assert(std::is_same_v<decltype(doubled), err::Result<int, LowCode>>);

    ASSERT_TRUE(doubled.has_value());
    EXPECT_EQ(doubled.value(), 14);
}

TEST(Composition, Transform_LeavesFailureUntouched) {
    auto not_doubled = load(false).transform([](int value) { return value * 2; });

    ASSERT_FALSE(not_doubled.has_value());
    EXPECT_EQ(not_doubled.error().code(), static_cast<unsigned>(LowCode::broken));
}

TEST(Composition, Transform_ToVoidYieldsStatus) {
    auto dropped = load(true).transform([](int) {});
    static_assert(std::is_same_v<decltype(dropped), err::Status<LowCode>>);

    EXPECT_TRUE(dropped.has_value());
}

TEST(Composition, AndThen_ChainsOnSuccessAndWidens) {
    auto chained = load(true).and_then([](int value) { return err::Result<int, Both>(value + 1); });
    static_assert(std::is_same_v<decltype(chained), err::Result<int, Both>>);

    ASSERT_TRUE(chained.has_value());
    EXPECT_EQ(chained.value(), 8);
}

TEST(Composition, AndThen_SkipsNextOnFailure) {
    auto chained = load(false).and_then([](int value) { return err::Result<int, Both>(value + 1); });

    ASSERT_FALSE(chained.has_value());
    EXPECT_EQ(chained.error().domain(), err::domain_id<LowCode>());
    EXPECT_EQ(chained.error().message(), "load failed");
}

TEST(Composition, OrElse_RecoversFromFailure) {
    auto recovered = load(false).or_else([](err::Error<LowCode>&&) {
        return err::Result<int, LowCode>(99);
    });

    ASSERT_TRUE(recovered.has_value());
    EXPECT_EQ(recovered.value(), 99);
}

TEST(Composition, OrElse_LeavesSuccessUntouched) {
    auto untouched = load(true).or_else([](err::Error<LowCode>&&) {
        return err::Result<int, LowCode>(99);
    });

    ASSERT_TRUE(untouched.has_value());
    EXPECT_EQ(untouched.value(), 7);
}

TEST(Composition, TransformError_MapsFailureToAnotherSpec) {
    auto retyped = load(false).transform_error([](err::Error<LowCode>&& cause) {
        err::Error<HighCode> wrapped(HighCode::wrapped);
        wrapped.set_cause(std::move(cause));
        return wrapped;
    });
    static_assert(std::is_same_v<decltype(retyped), err::Result<int, HighCode>>);

    ASSERT_FALSE(retyped.has_value());
    ASSERT_TRUE(retyped.error().has_cause());
    EXPECT_EQ(retyped.error().cause_domain(), err::domain_id<LowCode>());
}

TEST(Composition, Status_AndThen_ChainsOnSuccess) {
    auto chained = touch(true).and_then([] { return err::Result<int, Both>(3); });

    ASSERT_TRUE(chained.has_value());
    EXPECT_EQ(chained.value(), 3);
}

TEST(Composition, Status_TransformError_MapsFailureToAnotherSpec) {
    auto mapped = touch(false).transform_error([](err::Error<LowCode>&& cause) {
        err::Error<HighCode> wrapped(HighCode::wrapped);
        wrapped.set_cause(std::move(cause));
        return wrapped;
    });
    static_assert(std::is_same_v<decltype(mapped), err::Status<HighCode>>);

    EXPECT_FALSE(mapped.has_value());
}

TEST(Composition, UnwrapOr_ReturnsFallbackOnlyOnFailure) {
    EXPECT_EQ(load(true).unwrap_or(0), 7);
    EXPECT_EQ(load(false).unwrap_or(0), 0);
}

TEST(Composition, UnwrapOrElse_ComputesFallbackFromFailure) {
    auto fallback = load(false).unwrap_or_else([](err::Error<LowCode>&& failure) {
        return static_cast<int>(failure.code()) + 1;
    });

    EXPECT_EQ(fallback, 2);
}

TEST(Composition, Unwrap_ReturnsValueOnSuccess) {
    EXPECT_EQ(load(true).unwrap(), 7);
}

TEST(Composition, Expect_ReturnsValueOnSuccess) {
    EXPECT_EQ(std::move(load(true)).expect("value was loaded"), 7);
}

TEST(Composition, Ignore_DiscardsWithoutReporting) {
    load(false).ignore();
    touch(false).ignore();
}

TEST(Composition, Transform_AcceptsFunctionPointers) {
    err::Result<int, LowCode> value(21);

    auto doubled = std::move(value).transform(&twice);

    ASSERT_TRUE(doubled.has_value());
    EXPECT_EQ(doubled.value(), 42);
}

TEST(Composition, Transform_AcceptsRvalueMemberFunctions) {
    err::Result<Item, LowCode> value(std::in_place, 42);

    auto consumed = std::move(value).transform(&Item::consume);

    ASSERT_TRUE(consumed.has_value());
    EXPECT_EQ(consumed.value(), 42);
}

TEST(Composition, AndThen_AcceptsMemberFunctions) {
    err::Result<Item, LowCode> value(std::in_place, 41);

    auto chained = std::move(value).and_then(&Item::next);

    ASSERT_TRUE(chained.has_value());
    EXPECT_EQ(chained.value(), 42);
}

TEST(Composition, Transform_AcceptsMemberFunctionsThroughPointers) {
    Item item{42};
    err::Result<Item*, LowCode> value(&item);

    auto mapped = std::move(value).transform(&Item::read);

    ASSERT_TRUE(mapped.has_value());
    EXPECT_EQ(mapped.value(), 42);
}

TEST(Composition, Transform_AcceptsMemberFunctionsOnDerivedObjects) {
    err::Result<DerivedItem, LowCode> value(std::in_place, DerivedItem{{42}});

    auto mapped = std::move(value).transform(&Item::read);

    ASSERT_TRUE(mapped.has_value());
    EXPECT_EQ(mapped.value(), 42);
}

TEST(Composition, Transform_AcceptsMemberFunctionsThroughReferenceWrappers) {
    Item item{42};
    err::Result<std::reference_wrapper<Item>, LowCode> value(std::ref(item));

    auto mapped = std::move(value).transform(&Item::read);

    ASSERT_TRUE(mapped.has_value());
    EXPECT_EQ(mapped.value(), 42);
}

TEST(Composition, Transform_AcceptsMemberFunctionsThroughSmartPointers) {
    err::Result<std::unique_ptr<Item>, LowCode> value(std::make_unique<Item>(Item{42}));

    auto mapped = std::move(value).transform(&Item::read);

    ASSERT_TRUE(mapped.has_value());
    EXPECT_EQ(mapped.value(), 42);
}

TEST(Composition, Transform_AcceptsMemberFunctionsThroughPointerLikeObjects) {
    Item item{42};
    err::Result<IndirectItem, LowCode> value(std::in_place, &item);

    auto mapped = std::move(value).transform(&Item::read);

    ASSERT_TRUE(mapped.has_value());
    EXPECT_EQ(mapped.value(), 42);
}

TEST(Composition, Transform_ReadsMemberObjects) {
    err::Result<Item, LowCode> value(std::in_place, 42);

    auto mapped = std::move(value).transform(&Item::value);

    ASSERT_TRUE(mapped.has_value());
    EXPECT_EQ(mapped.value(), 42);
}

TEST(Composition, Transform_ReadsUnionMemberObjects) {
    err::Result<UnionItem, LowCode> value(std::in_place, UnionItem{42});

    auto mapped = std::move(value).transform(&UnionItem::value);

    ASSERT_TRUE(mapped.has_value());
    EXPECT_EQ(mapped.value(), 42);
}

TEST(Composition, Transform_MovesMemberObjects) {
    err::Result<Payload, LowCode> value(std::in_place, std::make_unique<int>(42));

    auto moved = std::move(value).transform(&Payload::value);
    static_assert(std::is_same_v<decltype(moved), err::Result<std::unique_ptr<int>, LowCode>>);

    ASSERT_TRUE(moved.has_value());
    EXPECT_EQ(*moved.value(), 42);
}

TEST(Composition, UnwrapOrElse_AcceptsMemberFunctions) {
    err::Result<int, LowCode> failure(err::fail(LowCode::broken));

    const auto recovered = std::move(failure).unwrap_or_else(&err::Error<LowCode>::code);

    EXPECT_EQ(recovered, 1);
}

#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
TEST(Composition, Transform_PropagatesExceptionsFromIndirectObjects) {
    err::Result<ThrowingItem, LowCode> value(std::in_place);

    EXPECT_THROW((void)std::move(value).transform(&Item::read), DereferenceFailure);
}
#endif

TEST(Composition, Transform_AcceptsWrappedCallables) {
    err::Result<int, LowCode> value(21);
    const auto map = [](int number) { return number * 2; };

    auto doubled = std::move(value).transform(std::ref(map));

    ASSERT_TRUE(doubled.has_value());
    EXPECT_EQ(doubled.value(), 42);
}

TEST(Composition, Status_Transform_AcceptsNoArgumentCallbacks) {
    err::Status<LowCode> status;

    auto value = std::move(status).transform([] { return 42; });

    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(value.value(), 42);
}

TEST(Composition, Transform_KeepsImplicitArgumentConversions) {
    err::Result<int, LowCode> value(42);

    auto narrowed = std::move(value).transform(&narrow);

    ASSERT_TRUE(narrowed.has_value());
    EXPECT_EQ(narrowed.value(), 42);
}

TEST(Composition, Transform_KeepsSignedToUnsignedArgumentConversion) {
    err::Result<int, LowCode> value(-1);

    auto converted = std::move(value).transform(&unsigned_value);

    ASSERT_TRUE(converted.has_value());
    EXPECT_EQ(converted.value(), std::numeric_limits<unsigned>::max());
}
