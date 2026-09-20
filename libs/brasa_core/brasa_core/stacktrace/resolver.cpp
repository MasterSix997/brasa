#include "resolver.hpp"
#include <brasa_core/stacktrace/another_provider.hpp>
#ifdef BRASA_CPPTRACE_ENABLED
#include <brasa_core/stacktrace/cpptrace_provider.hpp>
#endif

namespace brasa::core {
    [[nodiscard]] StackTrace capture_trace(
        uint32_t skip,
        const std::source_location&
    ) {
#ifdef BRASA_CPPTRACE_ENABLED
            return CppTraceProvider(skip + 1).capture();
#else
            std::ignore = skip;
            return StackTrace{};
#endif
    }
}
