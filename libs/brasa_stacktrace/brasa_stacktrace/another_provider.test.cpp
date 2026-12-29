#include <brasa_stacktrace/another_provider.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <utility>

using namespace brasa;

namespace {
    // Use line numbers as frame markers so the test can check order without capturing a live stack.
    std::shared_ptr<stacktrace::IStackTraceProvider> provider_of(uint32_t first_line, uint32_t second_line) {
        stacktrace::StackTrace trace;
        trace.add_frame({.line = first_line});
        trace.add_frame({.line = second_line});
        return std::make_shared<stacktrace::ExternalStackTraceProvider>(std::move(trace));
    }
}

TEST(CompositeStackTraceProvider, Capture_JoinsProvidersInOrder) {
    stacktrace::CompositeStackTraceProvider composite;
    composite.add_provider(provider_of(1, 2));
    composite.add_provider(nullptr);
    composite.add_provider(provider_of(3, 4));

    const auto trace = composite.capture();

    ASSERT_EQ(trace.size(), 4u);
    for (uint32_t index = 0; index < 4; ++index)
        EXPECT_EQ(trace.frames[index].line, index + 1);
}

TEST(CompositeStackTraceProvider, CaptureWithoutProviders_IsEmpty) {
    EXPECT_TRUE(stacktrace::CompositeStackTraceProvider{}.capture().empty());
}
