#include <gtest/gtest.h>

#include <brasa_error/brasa_error.hpp>

#if defined(BRASA_ERROR_C_API)
#include <brasa_error/c/bridge.hpp>
#endif

#if defined(BRASA_ERROR_FAULT)
#include <brasa_error/fault.hpp>
#endif

#if defined(BRASA_ERROR_CRASH)
#include <brasa_error/crash.hpp>
#endif

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <new>
#include <string>
#include <utility>

namespace {
    std::atomic<std::size_t> allocation_count{0};
    std::atomic<std::size_t> release_count{0};

    std::size_t allocations() {
        return allocation_count.load(std::memory_order_relaxed);
    }

    std::size_t releases() {
        return release_count.load(std::memory_order_relaxed);
    }

    void counted_release(void* block) noexcept {
        if (block)
            release_count.fetch_add(1, std::memory_order_relaxed);
        std::free(block);
    }

    void* counted_allocation(std::size_t size) noexcept {
        allocation_count.fetch_add(1, std::memory_order_relaxed);
        return std::malloc(size ? size : 1);
    }

    void* counted_allocation_or_throw(std::size_t size) {
        if (void* block = counted_allocation(size))
            return block;

#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
        throw std::bad_alloc();
#else
        std::abort();
#endif
    }
}

// `counted_default_allocator.cpp` calls these functions to count what the containers of `brasa_core` allocate.
namespace brasa::err::testing {
    void count_allocation() noexcept;
    void count_release() noexcept;

    void count_allocation() noexcept {
        allocation_count.fetch_add(1, std::memory_order_relaxed);
    }

    void count_release() noexcept {
        release_count.fetch_add(1, std::memory_order_relaxed);
    }
}

// These forms are replaced together because a block from `std::malloc()` must be freed with `std::free()`.
// The forms that receive an alignment are not replaced, so their allocations are not counted.
void* operator new(std::size_t size) {
    return counted_allocation_or_throw(size);
}

void* operator new[](std::size_t size) {
    return counted_allocation_or_throw(size);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    return counted_allocation(size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    return counted_allocation(size);
}

void operator delete(void* block) noexcept {
    counted_release(block);
}

void operator delete[](void* block) noexcept {
    counted_release(block);
}

void operator delete(void* block, std::size_t) noexcept {
    counted_release(block);
}

void operator delete[](void* block, std::size_t) noexcept {
    counted_release(block);
}

void operator delete(void* block, const std::nothrow_t&) noexcept {
    counted_release(block);
}

void operator delete[](void* block, const std::nothrow_t&) noexcept {
    counted_release(block);
}

namespace {
    enum class Code : unsigned { failed = 1 };
    enum class Lookup : unsigned { miss };
}

template<>
struct brasa::err::domain_traits<Lookup> {
    static constexpr bool capture_origin_trace = false;
};

TEST(CountedAllocations, ContainerOfTheBaseLibrary_IsCounted) {
    const auto before_allocation = allocations();
    const auto before_release = releases();
    { const brasa::String text("text"); }

    EXPECT_EQ(allocations(), before_allocation + 1);
    EXPECT_EQ(releases(), before_release + 1);
}

TEST(SuccessCost, ConstructingSuccess_AllocatesNothing) {
    const auto before = allocations();
    brasa::err::Result<int, Code> value(std::in_place, 42);
    brasa::err::Status<Code> status;

    EXPECT_TRUE(value.has_value());
    EXPECT_EQ(value.value(), 42);
    EXPECT_TRUE(status.has_value());
    EXPECT_EQ(allocations(), before);
}

TEST(SuccessCost, PropagatingSuccess_AllocatesNothing) {
    brasa::err::Result<int, Code> value(std::in_place, 42);

    const auto before = allocations();
    auto moved = std::move(value);
    brasa::err::Result<int, brasa::err::Group<Code>> widened(std::move(moved));

    ASSERT_TRUE(widened.has_value());
    EXPECT_EQ(widened.value(), 42);
    EXPECT_EQ(allocations(), before);
}

TEST(SuccessCost, SimpleFailure_MatchesOriginTraceProfile) {
    const auto before = allocations();
    brasa::err::Result<int, Code> failed(brasa::err::fail(Code::failed));

    ASSERT_FALSE(failed.has_value());
    if (brasa::err::captures_origin_trace()) {
        EXPECT_TRUE(failed.error().has_details());
        EXPECT_FALSE(failed.error().raw_frames().empty());
        EXPECT_TRUE(failed.error().message().empty());
        EXPECT_TRUE(failed.error().fields().empty());
        EXPECT_FALSE(failed.error().has_cause());
    } else {
        EXPECT_FALSE(failed.error().has_details());
        EXPECT_EQ(allocations(), before);
    }
}

TEST(SuccessCost, WideningFailure_AllocatesNothing) {
    brasa::err::Result<int, Code> failed(brasa::err::fail(Code::failed));

    const auto before = allocations();
    brasa::err::Result<int, brasa::err::Group<Code>> widened(std::move(failed));

    ASSERT_FALSE(widened.has_value());
    EXPECT_EQ(allocations(), before);
}

TEST(SuccessCost, EnrichingFailure_Allocates) {
    brasa::err::Result<int, brasa::err::Group<Code>> widened(brasa::err::fail(Code::failed));

    const auto before = allocations();
    widened.error().set_message(std::string(256, 'x'));

    EXPECT_TRUE(widened.error().has_details());
    EXPECT_EQ(widened.error().message().size(), 256u);
    EXPECT_GT(allocations(), before);
}

TEST(SuccessCost, OwnedMessage_IsTakenWithoutAllocation) {
    auto failure = brasa::err::fail(Lookup::miss).set_message("first");
    brasa::String text(std::string(256, 'x'));
    const char* const block = text.data();

    const auto before = allocations();
    failure.set_message(std::move(text));
    const auto after = allocations();

    EXPECT_EQ(after, before);
    EXPECT_EQ(failure.message().data(), block);
}

TEST(SuccessCost, EmptyMessage_AllocatesPayloadInsideLibrary) {
    auto failure = brasa::err::fail(Lookup::miss);

    const auto before = allocations();
    failure.set_message("");
    const auto after = allocations();

    EXPECT_TRUE(failure.has_details());
    EXPECT_TRUE(failure.message().empty());
    EXPECT_GT(after, before);
}

TEST(OwnershipCost, MoveAssignment_ReleasesOldCauseChainAndTransfersPayload) {
    const auto first_allocation = allocations();
    const auto first_release = releases();
    {
        auto target = brasa::err::fail(Lookup::miss);
        target.set_message(std::string(256, 't'));
        target.set_cause(brasa::err::fail(Lookup::miss)
                             .set_message(std::string(256, 'c'))
                             .set_cause(brasa::err::fail(Lookup::miss).set_message(std::string(256, 'd'))));
        auto source = brasa::err::fail(Lookup::miss).set_message(std::string(256, 's'));

        const auto before_move_allocation = allocations();
        const auto before_move_release = releases();
        target = std::move(source);
        const auto after_move_allocation = allocations();
        const auto after_move_release = releases();

        EXPECT_EQ(after_move_allocation, before_move_allocation);
        EXPECT_GT(after_move_release, before_move_release);
        EXPECT_FALSE(source.has_details());
        EXPECT_EQ(target.message().size(), 256u);
        EXPECT_EQ(target.message()[0], 's');
    }
    EXPECT_EQ(allocations() - first_allocation, releases() - first_release);
}

TEST(SuccessCost, FailureInOptedOutDomain_AllocatesNothing) {
    const auto before = allocations();
    brasa::err::Result<int, Lookup> missed(brasa::err::fail(Lookup::miss));

    ASSERT_FALSE(missed.has_value());
    EXPECT_FALSE(missed.error().has_details());
    EXPECT_EQ(allocations(), before);
}

#if defined(BRASA_ERROR_FAULT)
TEST(SuccessCost, UnitAndScopeWithoutFault_AllocateNothing) {
    int runs = 0;

    const auto before = allocations();
    const auto outcome = brasa::err::execution_unit({.name = "Frame"}, [&] {
        brasa::err::ContextScope scope("Update");
        ++runs;
    });

    EXPECT_FALSE(outcome.faulted());
    EXPECT_EQ(runs, 1);
    EXPECT_EQ(allocations(), before);
}
#endif

#if defined(BRASA_ERROR_FAULT)
namespace {
    class SilentPolicy final : public brasa::err::FaultPolicy {
    public:
        [[nodiscard]] brasa::err::Resolution resolve(const brasa::err::PolicyQuery&) const noexcept override { return {.report = false}; }
    };
}

TEST(SuccessCost, PassingAssert_AllocatesNothing) {
    const int index = 1;
    const int count = 3;

    const auto before = allocations();
    ERR_ASSERT_PRECONDITION(index < count, "index {} of {}", index, count);
    ERR_ASSERT_INVARIANT(count > 0);

    EXPECT_EQ(allocations(), before);
}

TEST(SuccessCost, SilencedReport_AllocatesNothing) {
    const SilentPolicy silent;

    const auto before = allocations();
    const auto outcome = brasa::err::execution_unit({.name = "Quiet", .policy = &silent}, [] {
        brasa::err::report(Code::failed, "long message that would not fit in a small string buffer {}", 42);
        brasa::err::report(Code::failed);
    });

    EXPECT_EQ(outcome.contamination(), 2u);
    EXPECT_EQ(allocations(), before);
}
#endif

#if defined(BRASA_ERROR_C_API)
TEST(OwnershipCost, CReset_ReleasesTransferredCauseChainOnce) {
    const auto first_allocation = allocations();
    const auto first_release = releases();
    auto owned = brasa::err::c::release(brasa::err::fail(Lookup::miss)
        .set_message(std::string(256, 'o'))
        .set_cause(brasa::err::fail(Lookup::miss)
        .set_message(std::string(256, 'c'))
        .set_cause(brasa::err::fail(Lookup::miss).set_message(std::string(256, 'd')))));

    const auto before_take_allocation = allocations();
    const auto before_take_release = releases();
    auto taken = brasa_error_take(&owned);
    brasa_error_reset(&owned);
    const auto after_take_allocation = allocations();
    const auto after_take_release = releases();

    EXPECT_EQ(after_take_allocation, before_take_allocation);
    EXPECT_EQ(after_take_release, before_take_release);
    EXPECT_FALSE(brasa_error_failed(&owned));
    EXPECT_TRUE(brasa_error_failed(&taken));

    brasa_error_reset(&taken);
    const auto after_reset_release = releases();
    brasa_error_reset(&taken);
    const auto after_repeated_reset_release = releases();
    const auto final_allocation = allocations();

    EXPECT_GT(after_reset_release, before_take_release);
    EXPECT_EQ(after_repeated_reset_release, after_reset_release);
    EXPECT_FALSE(brasa_error_failed(&taken));
    EXPECT_EQ(final_allocation - first_allocation, after_repeated_reset_release - first_release);
}

TEST(SuccessCost, CBridge_AllocatesNothingForSuccessOrBareFailure) {
    const auto before = allocations();
    auto success = brasa::err::c::from_status(brasa::err::Status<Lookup>());
    auto failure = brasa::err::c::from_status(brasa::err::Status<Lookup>(brasa::err::fail(Lookup::miss)));
    const auto after = allocations();

    EXPECT_FALSE(brasa_error_failed(&success));
    EXPECT_TRUE(brasa_error_failed(&failure));
    EXPECT_EQ(brasa_error_message(&failure).size, 0u);
    EXPECT_TRUE(brasa::err::c::view(failure).raw_frames().empty());
    EXPECT_EQ(after, before);

    brasa_error_reset(&success);
    brasa_error_reset(&failure);
}
#endif

#if defined(BRASA_ERROR_CRASH)
namespace {
    std::size_t g_integrity_allocations = 0;
}

TEST(SuccessCostDeathTest, Integrity_AllocatesNothingBeforeRestrictedCallback) {
    EXPECT_EXIT(
        {
            brasa::err::crash::install({.on_crash = [](const brasa::err::crash::CrashReport& report) {
                std::_Exit(report.restricted && allocations() == g_integrity_allocations ? 42 : 41);
            }});
            g_integrity_allocations = allocations();
            ERR_ASSERT_INTEGRITY(false);
        },
        ::testing::ExitedWithCode(42),
        "Integrity: false"
    );
}
#endif
