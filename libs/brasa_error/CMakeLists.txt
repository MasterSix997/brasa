if(BRASA_FEATURE_ERROR_C_API)
    if((MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
        AND DEFINED CMAKE_MSVC_RUNTIME_LIBRARY AND NOT CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "DLL$")
        message(FATAL_ERROR "Brasa error_c_api requires the dynamic MSVC runtime (CMAKE_MSVC_RUNTIME_LIBRARY ending in DLL)")
    endif()

    enable_language(C)

    add_library(brasa_error SHARED)
    target_sources(brasa_error PRIVATE brasa_error/c/error.cpp)
    target_sources(brasa_error PUBLIC FILE_SET HEADERS FILES brasa_error/c/error.h brasa_error/c/bridge.hpp)
    target_compile_definitions(brasa_error PUBLIC BRASA_ERROR_C_API=1)
else()
    add_library(brasa_error STATIC)
    target_compile_definitions(brasa_error PUBLIC BRASA_ERROR_STATIC_DEFINE)
endif()

target_sources(brasa_error PRIVATE
    brasa_error/result.cpp
    brasa_error/detail/error.cpp
    brasa_error/detail/field_value.cpp
    brasa_error/detail/report_text.cpp
)

target_sources(brasa_error PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        brasa_error/export.h
        brasa_error/brasa_error.hpp
        brasa_error/result.hpp
        brasa_error/format.hpp
        brasa_error/detail/domain.hpp
        brasa_error/detail/domain_info.hpp
        brasa_error/detail/error.hpp
        brasa_error/detail/error_view.hpp
        brasa_error/detail/group.hpp
        brasa_error/detail/propagate.hpp
        brasa_error/detail/record.hpp
        brasa_error/detail/storage.h
)

if(BRASA_FEATURE_ERROR_FAULT)
    target_sources(brasa_error PRIVATE
        brasa_error/fault/context.cpp
        brasa_error/fault/fault.cpp
        brasa_error/fault/policy.cpp
        brasa_error/fault/report.cpp
        brasa_error/fault/unit.cpp
        brasa_error/fault/detail/transport.hpp
    )

    if(WIN32)
        target_sources(brasa_error PRIVATE brasa_error/fault/detail/debugger_win32.cpp)
    else()
        target_sources(brasa_error PRIVATE brasa_error/fault/detail/debugger_posix.cpp)
    endif()

    target_sources(brasa_error PUBLIC
        FILE_SET HEADERS
        FILES
            brasa_error/fault.hpp
            brasa_error/fault/assert.hpp
            brasa_error/fault/context.hpp
            brasa_error/fault/fault.hpp
            brasa_error/fault/policy.hpp
            brasa_error/fault/raise.hpp
            brasa_error/fault/report.hpp
            brasa_error/fault/unit.hpp
    )

    target_compile_definitions(brasa_error PUBLIC BRASA_ERROR_FAULT=1)
else()
    target_sources(brasa_error PRIVATE brasa_error/detail/without_faults.cpp)
endif()

if(BRASA_FEATURE_ERROR_CRASH)
    target_sources(brasa_error PRIVATE
        brasa_error/crash/crash.cpp
        brasa_error/crash/detail/platform.hpp
    )

    if(WIN32)
        target_sources(brasa_error PRIVATE brasa_error/crash/detail/crash_win32.cpp)
    else()
        target_sources(brasa_error PRIVATE brasa_error/crash/detail/crash_posix.cpp)
    endif()

    target_sources(brasa_error PUBLIC
        FILE_SET HEADERS
        FILES
            brasa_error/crash.hpp
            brasa_error/crash/crash.hpp
            brasa_error/crash/run_main.hpp
    )

    target_compile_definitions(brasa_error PUBLIC BRASA_ERROR_CRASH=1)
else()
    target_sources(brasa_error PRIVATE brasa_error/detail/without_crash.cpp)
endif()

target_compile_features(brasa_error PUBLIC cxx_std_20)
set_target_properties(brasa_error PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)

brasa_apply_module(error)

if(BRASA_INSTALL)
    brasa_install_module(error)
endif()

if(BRASA_BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(BRASA_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
