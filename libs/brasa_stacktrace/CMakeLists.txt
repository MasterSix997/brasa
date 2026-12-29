add_library(brasa_stacktrace STATIC)

target_sources(brasa_stacktrace PRIVATE
    brasa_stacktrace/resolver.cpp
)

target_sources(brasa_stacktrace PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        brasa_stacktrace/another_provider.hpp
        brasa_stacktrace/resolver.hpp
        brasa_stacktrace/stack_trace.hpp
)

if(BRASA_FEATURE_STACKTRACE_CPPTRACE)
    target_compile_definitions(brasa_stacktrace PRIVATE BRASA_CPPTRACE_ENABLED)
endif()

brasa_apply_module(stacktrace)
