include_guard(GLOBAL)

# Use for standalone checks that need the same development settings as tests and benchmarks.
# On Windows, the check is built beside the module DLL so the loader can find it.
function(brasa_configure_check target id)
    brasa_apply_development(${target})
    set_target_properties(${target} PROPERTIES
        CXX_EXTENSIONS OFF
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
    )

    get_target_property(type brasa::${id} TYPE)
    if(WIN32 AND type STREQUAL "SHARED_LIBRARY")
        set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<TARGET_FILE_DIR:brasa::${id}>")
    endif()
endfunction()

# Builds a GoogleTest executable from the test sources and gives each CTest case the prefix `brasa.<id>.`.
#
#   brasa_add_tests(<id> [TARGET <name>] [LIBRARIES <library>...] [ENVIRONMENT <name>=<value>] SOURCES <file>...)
#
# Pass only `SOURCES` for tests that link the module's public target.
# Use `LIBRARIES` to replace that link with the targets needed by tests of internals.
# Use `TARGET` to name a separate executable. The default is `brasa_<id>_tests`, which you can also configure with CMake commands.
# `ENVIRONMENT` sets one variable for the test runs. Discovery does not use it.
function(brasa_add_tests id)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "TARGET;ENVIRONMENT" "LIBRARIES;SOURCES")
    brasa_check_arguments(arg)
    brasa_require(MODULES "${id}")

    if(NOT arg_SOURCES)
        message(FATAL_ERROR "Brasa ${id}: brasa_add_tests requires SOURCES")
    endif()

    if(NOT arg_TARGET)
        set(arg_TARGET brasa_${id}_tests)
    endif()

    if(NOT arg_LIBRARIES)
        set(arg_LIBRARIES brasa::${id})
    endif()

    brasa_make_external(googletest)
    include(GoogleTest)

    add_executable(${arg_TARGET} ${arg_SOURCES})
    target_link_libraries(${arg_TARGET} PRIVATE ${arg_LIBRARIES} GTest::gtest_main)
    brasa_configure_check(${arg_TARGET} ${id})

    set(properties "")
    if(arg_ENVIRONMENT)
        set(properties PROPERTIES ENVIRONMENT "${arg_ENVIRONMENT}")
    endif()

    gtest_discover_tests(${arg_TARGET} TEST_PREFIX "brasa.${id}." DISCOVERY_MODE PRE_TEST ${properties})
endfunction()

# Builds `brasa_<id>_benchmarks` from the source list and links it to the module. Run the executable directly, outside CTest.
#
#   brasa_add_benchmarks(<id> SOURCES <file>...)
function(brasa_add_benchmarks id)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES")
    brasa_check_arguments(arg)
    brasa_require(MODULES "${id}")

    if(NOT arg_SOURCES)
        message(FATAL_ERROR "Brasa ${id}: brasa_add_benchmarks requires SOURCES")
    endif()

    brasa_make_external(benchmark)

    set(target brasa_${id}_benchmarks)
    add_executable(${target} ${arg_SOURCES})
    target_link_libraries(${target} PRIVATE brasa::${id} benchmark::benchmark_main)
    brasa_configure_check(${target} ${id})
endfunction()
