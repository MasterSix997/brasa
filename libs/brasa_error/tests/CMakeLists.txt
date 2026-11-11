brasa_make_external(googletest)
include(GoogleTest)

add_executable(brasa_error_tests
    domain_tests.cpp
    error_tests.cpp
    result_tests.cpp
    composition_tests.cpp
    propagation_tests.cpp
    metadata_tests.cpp
)

if(BRASA_FEATURE_ERROR_FAULT)
    target_sources(brasa_error_tests
        PRIVATE
        fault_tests.cpp
        unit_tests.cpp
        policy_tests.cpp
        assert_tests.cpp
        report_tests.cpp
        stress_tests.cpp
    )
endif()

if(BRASA_FEATURE_ERROR_CRASH)
    target_sources(brasa_error_tests PRIVATE crash_tests.cpp)
endif()

if(BRASA_FEATURE_ERROR_C_API)
    target_sources(brasa_error_tests PRIVATE c_api_tests.cpp c_header_check.c)
    set_target_properties(brasa_error_tests PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)

    add_library(brasa_error_c_api_producer SHARED c_api_producer.cpp)
    target_link_libraries(brasa_error_c_api_producer PRIVATE brasa::error)
    target_compile_definitions(brasa_error_c_api_producer PRIVATE BRASA_ERROR_TEST_PRODUCER_BUILD)
    target_link_libraries(brasa_error_tests PRIVATE brasa_error_c_api_producer)
    set_target_properties(brasa_error_c_api_producer PROPERTIES CXX_EXTENSIONS OFF)

    if(WIN32)
        set_target_properties(brasa_error_c_api_producer PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<TARGET_FILE_DIR:brasa_error>")
    endif()
endif()

get_target_property(error_cost_sources brasa_error SOURCES)
list(FILTER error_cost_sources INCLUDE REGEX "\\.cpp$")
list(TRANSFORM error_cost_sources PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/../")

add_library(brasa_error_cost_instrumented STATIC ${error_cost_sources})
target_include_directories(brasa_error_cost_instrumented PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(brasa_error_cost_instrumented PUBLIC brasa::core)
get_target_property(error_cost_definitions brasa_error INTERFACE_COMPILE_DEFINITIONS)
target_compile_definitions(brasa_error_cost_instrumented PUBLIC ${error_cost_definitions} BRASA_ERROR_STATIC_DEFINE)
target_compile_features(brasa_error_cost_instrumented PUBLIC cxx_std_20)
set_target_properties(brasa_error_cost_instrumented PROPERTIES CXX_EXTENSIONS OFF)

add_executable(brasa_error_success_cost_tests success_cost_tests.cpp)
target_link_libraries(brasa_error_success_cost_tests PRIVATE brasa_error_cost_instrumented GTest::gtest_main)

target_link_libraries(brasa_error_tests PRIVATE brasa::error GTest::gtest_main)
foreach(target IN ITEMS brasa_error_tests brasa_error_success_cost_tests)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)

    if(BRASA_FEATURE_ERROR_C_API AND WIN32)
        set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<TARGET_FILE_DIR:brasa_error>")
    endif()

    gtest_discover_tests(${target} TEST_PREFIX "brasa.error." DISCOVERY_MODE PRE_TEST)
endforeach()

if(BRASA_FEATURE_ERROR_FAULT)
    # The library built again without exceptions, where every fault must report and abort instead of unwinding.
    get_target_property(error_sources brasa_error SOURCES)
    list(FILTER error_sources INCLUDE REGEX "\.cpp$")
    list(TRANSFORM error_sources PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/../")

    add_library(brasa_error_without_exceptions STATIC ${error_sources})
    target_include_directories(brasa_error_without_exceptions PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_link_libraries(brasa_error_without_exceptions PUBLIC brasa::core)
    get_target_property(error_definitions brasa_error INTERFACE_COMPILE_DEFINITIONS)
    target_compile_definitions(brasa_error_without_exceptions PUBLIC ${error_definitions} BRASA_ERROR_STATIC_DEFINE)
    target_compile_features(brasa_error_without_exceptions PUBLIC cxx_std_20)

    if(MSVC)
        target_compile_options(brasa_error_without_exceptions PUBLIC /EHs-c-)
        target_compile_definitions(brasa_error_without_exceptions PUBLIC _HAS_EXCEPTIONS=0)
    else()
        target_compile_options(brasa_error_without_exceptions PUBLIC -fno-exceptions)
        # Clang on the MSVC standard library still needs the library told that exceptions are off.
        if(CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
            target_compile_definitions(brasa_error_without_exceptions PUBLIC _HAS_EXCEPTIONS=0)
        endif()
    endif()
    set_target_properties(brasa_error_without_exceptions PROPERTIES CXX_EXTENSIONS OFF)

    add_executable(brasa_error_without_exceptions_check without_exceptions_check.cpp)
    target_link_libraries(brasa_error_without_exceptions_check PRIVATE brasa_error_without_exceptions)
    set_target_properties(brasa_error_without_exceptions_check PROPERTIES CXX_EXTENSIONS OFF)
    add_test(NAME brasa.error.WithoutExceptions.Raise_ReportsAndAborts COMMAND brasa_error_without_exceptions_check)
    set_tests_properties(brasa.error.WithoutExceptions.Raise_ReportsAndAborts
        PROPERTIES
        PASS_REGULAR_EXPRESSION "required Unit, aborting: containment is unavailable in a build without exceptions"
        FAIL_REGULAR_EXPRESSION "unit returned after a raise|containment reported as available"
    )
endif()

if(UNIX AND NOT APPLE AND BRASA_FEATURE_ERROR_CRASH)
    add_executable(brasa_error_platform_failure_check platform_failure_check.cpp)
    target_link_libraries(brasa_error_platform_failure_check PRIVATE brasa::error ${CMAKE_DL_LIBS})
    set_target_properties(brasa_error_platform_failure_check PROPERTIES CXX_EXTENSIONS OFF ENABLE_EXPORTS ON)
    add_test(NAME brasa.error.Crash.Install_RejectsFailedAlternateStack COMMAND brasa_error_platform_failure_check stack)
    add_test(NAME brasa.error.Crash.Install_RollsBackFailedSignalHook COMMAND brasa_error_platform_failure_check action)
    add_test(NAME brasa.error.Crash.Signal_AvoidsUnwinding COMMAND brasa_error_platform_failure_check signal)
    add_test(NAME brasa.error.Crash.Uninstall_RejectsFailedRestoration COMMAND brasa_error_platform_failure_check uninstall)
    add_test(NAME brasa.error.Crash.ThreadGuard_RejectsFailedAlternateStack COMMAND brasa_error_platform_failure_check attach)
endif()
