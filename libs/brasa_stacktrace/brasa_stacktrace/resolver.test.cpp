#include <brasa_stacktrace/resolver.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>

#if defined(_MSC_VER)
#include <intrin.h>
#endif

using namespace brasa;

#if defined(BRASA_CPPTRACE_ENABLED)
namespace {
    volatile std::uintptr_t g_return_address = 0;
    volatile int g_next_statement = 0;

#if defined(_MSC_VER)
    __declspec(noinline) void record_return_address() {
        g_return_address = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    }
#else
    [[gnu::noinline]] void record_return_address() {
        g_return_address = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0));
    }
#endif
}
#endif

TEST(Resolver, ResolveTrace_KeepsOrderAndAddressOfUnknownCode) {
    // Use small addresses to keep the fixture independent of loaded modules and debug symbols.
    const std::uintptr_t addresses[] = {0x20, 0x10};

    const auto trace = stacktrace::resolve_trace(addresses);

    ASSERT_EQ(trace.size(), 2u);
    EXPECT_EQ(trace.frames[0].instruction_address, "0x20");
    EXPECT_EQ(trace.frames[1].instruction_address, "0x10");
}

TEST(Resolver, ResolveTraceWithoutAddresses_IsEmpty) {
    EXPECT_TRUE(stacktrace::resolve_trace({}).empty());
}

#if defined(BRASA_CPPTRACE_ENABLED)
TEST(Resolver, CaptureTrace_SkipsNewestFrames) {
    const auto full = stacktrace::capture_trace();
    const auto skipped = stacktrace::capture_trace(1);

    ASSERT_FALSE(full.empty());
    EXPECT_LT(skipped.size(), full.size());
}

TEST(Resolver, CaptureTrace_StartsAtTheCaller) {
    constexpr std::uint32_t call_line = __LINE__ + 1;
    const auto trace = stacktrace::capture_trace();
    g_next_statement = 1;

    ASSERT_FALSE(trace.empty());
    if (trace.frames[0].line == 0)
        GTEST_SKIP() << "this build has no line information";

    EXPECT_EQ(trace.frames[0].line, call_line);
}

TEST(Resolver, CaptureTrace_KeepsAddressOfEveryFrame) {
    const auto trace = stacktrace::capture_trace();

    ASSERT_FALSE(trace.empty());
    EXPECT_TRUE(std::ranges::all_of(trace.frames, [](const stacktrace::StackFrame& frame) {
        return frame.instruction_address.has_value() && frame.instruction_address != "0x0";
    }));
}

TEST(Resolver, ResolveTrace_FindsLineOfTheCall) {
    constexpr std::uint32_t call_line = __LINE__ + 1;
    record_return_address();
    g_next_statement = 1;

    const std::uintptr_t addresses[] = {g_return_address};
    const auto trace = stacktrace::resolve_trace(addresses);

    ASSERT_FALSE(trace.empty());
    if (trace.frames[0].line == 0)
        GTEST_SKIP() << "this build has no line information";

    EXPECT_EQ(trace.frames[0].line, call_line);
}
#else
TEST(Resolver, CaptureTraceWithoutBackend_IsEmpty) {
    EXPECT_TRUE(stacktrace::capture_trace().empty());
}
#endif
