brasa_add_tests(stacktrace SOURCES
    ../brasa_stacktrace/another_provider.test.cpp
    ../brasa_stacktrace/resolver.test.cpp
)

if(BRASA_FEATURE_STACKTRACE_CPPTRACE)
    target_compile_definitions(brasa_stacktrace_tests PRIVATE BRASA_CPPTRACE_ENABLED)
endif()
