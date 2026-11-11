#include <gtest/gtest.h>

#include "error_domains.hpp"

#include <array>
#include <stdexcept>
#include <thread>
#include <utility>

using namespace brasa;
using namespace brasa::err::testing;

namespace {
    struct AggregateCounted {
        static inline int alive = 0;

        AggregateCounted() { ++alive; }
        ~AggregateCounted() { --alive; }
    };

    struct Counted {
        int* live;

        explicit Counted(int& count) noexcept
            : live(&count) {
            ++*live;
        }
        Counted(Counted&& other) noexcept
            : live(std::exchange(other.live, nullptr)) {}
        Counted(const Counted&) = delete;

        ~Counted() {
            if (live) {
                --*live;
            }
        }
    };

    struct CopyOrMove {
        int* copies;
        int* moves;

        CopyOrMove(int& copy_count, int& move_count) noexcept
            : copies(&copy_count), moves(&move_count) {}
        CopyOrMove(const CopyOrMove& other) noexcept
            : copies(other.copies), moves(other.moves) { ++*copies; }
        CopyOrMove(CopyOrMove&& other) noexcept
            : copies(other.copies), moves(other.moves) { ++*moves; }
    };
}

TEST(Result, MoveConstruction_TransfersLifetimeOwnership) {
    int live = 0;
    {
        err::Result<Counted, FileCode> value(std::in_place, live);
        ASSERT_TRUE(value.has_value());
        EXPECT_EQ(live, 1);

        auto moved = std::move(value);
        EXPECT_TRUE(moved.has_value());
        EXPECT_EQ(live, 1);
    }
    EXPECT_EQ(live, 0);
}

TEST(Result, DirectValueConstruction_BuildsSuccessArm) {
    FileResult value = 7;

    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(value.value(), 7);
}

TEST(Result, Widening_PreservesSuccessValue) {
    FileResult value(std::in_place, 42);
    AppResult widened(std::move(value));

    ASSERT_TRUE(widened.has_value());
    EXPECT_EQ(widened.value(), 42);
}

TEST(Result, Assignment_SwitchesArmWithoutEmptyState) {
    FileResult target(std::in_place, 1);
    target = FileResult(err::fail(FileCode::missing));
    ASSERT_FALSE(target.has_value());
    EXPECT_EQ(target.error().code(), static_cast<uint32_t>(FileCode::missing));

    target = FileResult(std::in_place, 5);
    ASSERT_TRUE(target.has_value());
    EXPECT_EQ(target.value(), 5);
}

TEST(Status, DefaultConstruction_HasValue) {
    err::Status<FileCode> ok;

    ASSERT_TRUE(ok.has_value());
    ok.value();
}

TEST(Status, Assignment_SwitchesArmWithoutEmptyState) {
    err::Status<FileCode> status;
    status = err::Status<FileCode>(err::fail(FileCode::missing));
    EXPECT_FALSE(status.has_value());

    status = err::Status<FileCode>();
    EXPECT_TRUE(status.has_value());
}

TEST(Status, Widening_PreservesFailureCode) {
    err::Status<FileCode> failed(err::fail(FileCode::missing));
    err::Status<Errors> widened(std::move(failed));

    ASSERT_FALSE(widened.has_value());
    EXPECT_EQ(widened.error().code(), static_cast<uint32_t>(FileCode::missing));
}

TEST(Result, MoveBetweenThreads_PreservesOwnedError) {
    constexpr auto message = "owned by worker";

    auto error = err::fail(FileCode::missing);
    error.set_message(message);
    err::Status<FileCode> status(std::move(error));

    std::thread worker([=, owned = std::move(status)]() mutable {
        EXPECT_FALSE(owned.has_value());
        EXPECT_EQ(owned.error().message(), message);
    });
    worker.join();
}

#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
namespace {
    struct ThrowOnMove {
        ThrowOnMove() = default;
        ThrowOnMove(ThrowOnMove&&) { throw std::runtime_error("move failed"); }
    };
}

TEST(Result, FailedMove_PreservesSourceState) {
    err::Result<ThrowOnMove, FileCode> source(std::in_place);

    EXPECT_THROW({ [[maybe_unused]] auto target = std::move(source); }, std::runtime_error);
    EXPECT_TRUE(source.has_value());
}
#endif

TEST(Result, ConstValue_RemainsReadable) {
    err::Result<const int, FileCode> value(std::in_place, 42);

    EXPECT_EQ(value.value(), 42);
}

TEST(Result, ConstValue_MoveConstructionCopiesPayload) {
    int copies = 0;
    int moves = 0;
    err::Result<const CopyOrMove, FileCode> value(std::in_place, copies, moves);

    auto moved = std::move(value);

    EXPECT_TRUE(moved.has_value());
    EXPECT_EQ(copies, 1);
    EXPECT_EQ(moves, 0);
}

TEST(Result, VolatileValue_RemainsReadable) {
    err::Result<volatile int, FileCode> value(std::in_place, 42);

    EXPECT_EQ(static_cast<int>(value.value()), 42);
}

TEST(Result, AggregateValue_KeepsElementLifetimes) {
    EXPECT_EQ(AggregateCounted::alive, 0);

    {
        err::Result<std::array<std::array<AggregateCounted, 3>, 2>, FileCode> value(std::in_place);

        EXPECT_TRUE(value.has_value());
        EXPECT_EQ(AggregateCounted::alive, 6);
    }

    EXPECT_EQ(AggregateCounted::alive, 0);
}

TEST(Result, Construction_KeepsImplicitArgumentConversions) {
    err::Result<short, FileCode> value(42);

    EXPECT_EQ(value.value(), 42);
}
