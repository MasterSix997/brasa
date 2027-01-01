brasa_add_tests(error SOURCES
    domain_tests.cpp
    error_tests.cpp
    result_tests.cpp
    composition_tests.cpp
    propagation_tests.cpp
    metadata_tests.cpp
)

# Keep the `Result<volatile int>` coverage under strict warnings. C++20 deprecates returning a volatile value.
set_source_files_properties(result_tests.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:Clang>:-Wno-deprecated-volatile>;$<$<CXX_COMPILER_ID:GNU>:-Wno-volatile>"
)

if(BRASA_FEATURE_ERROR_FAULT)
    if(BRASA_DISABLE_EXCEPTIONS)
        # Use a separate process to check that a fault in a required unit reports unavailable containment and aborts.
        add_executable(brasa_error_without_exceptions_check without_exceptions_check.cpp)
        target_link_libraries(brasa_error_without_exceptions_check PRIVATE brasa::error)
        brasa_configure_check(brasa_error_without_exceptions_check error)
        add_test(NAME brasa.error.WithoutExceptions.Raise_ReportsAndAborts COMMAND brasa_error_without_exceptions_check)
        set_tests_properties(brasa.error.WithoutExceptions.Raise_ReportsAndAborts
            PROPERTIES
            PASS_REGULAR_EXPRESSION "required Unit, aborting: containment is unavailable in a build without exceptions"
            FAIL_REGULAR_EXPRESSION "unit returned after a raise|containment reported as available"
        )
    else()
        target_sources(brasa_error_tests PRIVATE
            fault_tests.cpp
            unit_tests.cpp
            policy_tests.cpp
            assert_tests.cpp
            report_tests.cpp
            stress_tests.cpp
        )
    endif()
endif()

if(BRASA_FEATURE_ERROR_CRASH AND NOT BRASA_DISABLE_EXCEPTIONS)
    target_sources(brasa_error_tests PRIVATE crash_tests.cpp)
endif()

if(BRASA_FEATURE_ERROR_C_API)
    target_sources(brasa_error_tests PRIVATE c_api_tests.cpp c_header_check.c)

    add_library(brasa_error_c_api_producer SHARED c_api_producer.cpp)
    target_link_libraries(brasa_error_c_api_producer PRIVATE brasa::error)
    target_compile_definitions(brasa_error_c_api_producer PRIVATE BRASA_ERROR_TEST_PRODUCER_BUILD)
    brasa_configure_check(brasa_error_c_api_producer error)
    target_link_libraries(brasa_error_tests PRIVATE brasa_error_c_api_producer)
endif()

# Link a static copy so the test's replacement `operator new` counts allocations inside `brasa_error` even in a DLL build.
get_target_property(error_sources brasa_error SOURCES)
list(FILTER error_sources INCLUDE REGEX "\\.cpp$")
list(TRANSFORM error_sources PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/../")
get_target_property(error_definitions brasa_error INTERFACE_COMPILE_DEFINITIONS)
get_target_property(error_libraries brasa_error INTERFACE_LINK_LIBRARIES)

add_library(brasa_error_cost_instrumented STATIC ${error_sources})
target_include_directories(brasa_error_cost_instrumented PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(brasa_error_cost_instrumented PUBLIC ${error_libraries})
target_compile_definitions(brasa_error_cost_instrumented PUBLIC ${error_definitions} BRASA_ERROR_STATIC_DEFINE)
target_compile_features(brasa_error_cost_instrumented PUBLIC cxx_std_20)
set_target_properties(brasa_error_cost_instrumented PROPERTIES CXX_EXTENSIONS OFF)
brasa_apply_development(brasa_error_cost_instrumented)

brasa_add_tests(error
    TARGET brasa_error_success_cost_tests
    LIBRARIES brasa_error_cost_instrumented
    SOURCES success_cost_tests.cpp counted_default_allocator.cpp
)

if(UNIX AND NOT APPLE AND BRASA_FEATURE_ERROR_CRASH)
    add_executable(brasa_error_platform_failure_check platform_failure_check.cpp)
    target_link_libraries(brasa_error_platform_failure_check PRIVATE brasa::error ${CMAKE_DL_LIBS})
    brasa_configure_check(brasa_error_platform_failure_check error)
    set_target_properties(brasa_error_platform_failure_check PROPERTIES ENABLE_EXPORTS ON)
    add_test(NAME brasa.error.Crash.Install_RejectsFailedAlternateStack COMMAND brasa_error_platform_failure_check stack)
    add_test(NAME brasa.error.Crash.Install_RollsBackFailedSignalHook COMMAND brasa_error_platform_failure_check action)
    add_test(NAME brasa.error.Crash.Signal_AvoidsUnwinding COMMAND brasa_error_platform_failure_check signal)
    add_test(NAME brasa.error.Crash.Uninstall_RejectsFailedRestoration COMMAND brasa_error_platform_failure_check uninstall)
    add_test(NAME brasa.error.Crash.ThreadGuard_RejectsFailedAlternateStack COMMAND brasa_error_platform_failure_check attach)
endif()
