#include <brasa_core/string_view.hpp>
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
    // Written on the line after a call, so that the return address can belong to that line instead of the line of the call.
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
    // No module is loaded at such low addresses, so the lookup finds nothing.
    const std::uintptr_t addresses[] = {0x20, 0x10};

    const auto trace = stacktrace::resolve_trace(addresses);

    ASSERT_EQ(trace.size(), 2u);
    EXPECT_EQ(trace.frames[0].instruction_address, "0x20");
    EXPECT_EQ(trace.frames[1].instruction_address, "0x10");
}

TEST(Resolver, ResolveTrace_KeepsZeroAddress) {
    const std::uintptr_t addresses[] = {0x0, 0x10};

    const auto trace = stacktrace::resolve_trace(addresses);

    ASSERT_EQ(trace.size(), 2u);
    EXPECT_EQ(trace.frames[0].instruction_address, "0x0");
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

TEST(Resolver, CaptureTrace_DoesNotReportModuleAsSourceFile) {
    // The oldest frames belong to the system, which has no source information.
    const auto trace = stacktrace::capture_trace();

    for (const auto& frame : trace.frames) {
        const StringView path = frame.file_path;
        EXPECT_FALSE(path.ends_with(".exe") || path.ends_with(".dll") || path.ends_with(".DLL")) << frame.file_path.c_str();
        EXPECT_TRUE(frame.file_path.empty() || !frame.module_name.has_value());
    }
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
