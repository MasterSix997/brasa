function(brasa_fetch_benchmark)
    set(FETCHCONTENT_TRY_FIND_PACKAGE_MODE NEVER)
    set(BENCHMARK_ENABLE_TESTING OFF)
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF)
    set(BENCHMARK_ENABLE_WERROR OFF)
    set(BENCHMARK_ENABLE_INSTALL OFF)
    set(BENCHMARK_INSTALL_DOCS OFF)

    FetchContent_Declare(benchmark
        GIT_REPOSITORY https://github.com/google/benchmark.git
        GIT_TAG eddb0241389718a23a42db6af5f0164b6e0139af
        SYSTEM
    )
    FetchContent_MakeAvailable(benchmark)

    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 22)
        target_compile_options(benchmark PRIVATE -Wno-c2y-extensions)
        target_compile_options(benchmark_main PRIVATE -Wno-c2y-extensions)
    endif()
endfunction()

brasa_declare_external(benchmark
    TARGET benchmark::benchmark_main
    PACKAGE benchmark
    VERSION 1.9.4
    CONFIGURE_FUNCTION brasa_fetch_benchmark
)
