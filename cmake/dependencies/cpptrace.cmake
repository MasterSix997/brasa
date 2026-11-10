function(brasa_fetch_cpptrace)
    set(FETCHCONTENT_TRY_FIND_PACKAGE_MODE NEVER)
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
    set(CPPTRACE_BUILD_TESTING OFF)
    set(CPPTRACE_BUILD_BENCHMARKING OFF)
    set(CPPTRACE_BUILD_TOOLS OFF)
    set(CPPTRACE_BUILD_SHARED OFF)
    set(CMAKE_SKIP_INSTALL_RULES OFF)
    set(exclude)
    if(NOT BRASA_INSTALL)
        set(CMAKE_SKIP_INSTALL_RULES ON)
        set(exclude EXCLUDE_FROM_ALL)
    endif()

    set(CPPTRACE_DISABLE_CXX_20_MODULES ON)
    set(CPPTRACE_USE_EXTERNAL_LIBDWARF OFF)
    set(CPPTRACE_USE_EXTERNAL_ZSTD OFF)
    set(CPPTRACE_LIBDWARF_TAG 5dfb2cd2aacf2bf473e5bfea79e41289f88b3a5f)
    set(CPPTRACE_LIBDWARF_SHALLOW OFF)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    set(BUILD_NON_SHARED ON)
    set(BUILD_SHARED OFF)
    set(DO_TESTING OFF)
    set(BUILD_DWARFEXAMPLE OFF)
    set(BUILD_DWARFGEN OFF)
    if(UNIX OR MINGW)
        brasa_fetch_trace_compression()
        FetchContent_Declare(zstd
            URL https://github.com/facebook/zstd/releases/download/v1.5.7/zstd-1.5.7.tar.gz
            URL_HASH SHA256=eb33e51f49a15e023950cd7825ca74a4a2b43db8354825ac24fc1b7ee09e6fa3
            SOURCE_SUBDIR build/cmake
            ${exclude}
            SYSTEM
        )
        FetchContent_Declare(libdwarf
            GIT_REPOSITORY https://github.com/jeremy-rifkin/libdwarf-lite.git
            GIT_TAG 5dfb2cd2aacf2bf473e5bfea79e41289f88b3a5f
            ${exclude}
            SYSTEM
        )
    endif()

    FetchContent_Declare(cpptrace
        GIT_REPOSITORY https://github.com/jeremy-rifkin/cpptrace.git
        GIT_TAG 3db8da80111171c219ab5839905771386bee06b3
        ${exclude}
        SYSTEM
    )
    FetchContent_MakeAvailable(cpptrace)
    if(BRASA_INSTALL)
        install(FILES "${cpptrace_SOURCE_DIR}/LICENSE" DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/cpptrace")
        if(UNIX OR MINGW)
            FetchContent_GetProperties(zstd)
            FetchContent_GetProperties(libdwarf)
            install(
                FILES "${zstd_SOURCE_DIR}/LICENSE" "${zstd_SOURCE_DIR}/COPYING"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/zstd"
            )
            install(FILES "${libdwarf_SOURCE_DIR}/COPYING" DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/libdwarf")
        endif()
    endif()
endfunction()

function(brasa_fetch_trace_compression)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
    set(ZLIB_BUILD_EXAMPLES OFF)
    set(SKIP_INSTALL_ALL ON)
    FetchContent_Declare(zlib
        GIT_REPOSITORY https://github.com/madler/zlib.git
        GIT_TAG 51b7f2abdade71cd9bb0e7a373ef2610ec6f9daf
        EXCLUDE_FROM_ALL
        SYSTEM
    )
    FetchContent_MakeAvailable(zlib)
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
    set_target_properties(zlibstatic PROPERTIES EXPORT_NAME ZLIB)
    set_property(
        TARGET zlibstatic
        PROPERTY INTERFACE_INCLUDE_DIRECTORIES
            "$<BUILD_INTERFACE:${zlib_SOURCE_DIR}>;$<BUILD_INTERFACE:${zlib_BINARY_DIR}>;$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
    )
    export(TARGETS zlibstatic FILE "${zlib_BINARY_DIR}/ZLIBTargets.cmake" NAMESPACE ZLIB::)
    if(BRASA_INSTALL)
        install(TARGETS zlibstatic EXPORT BrasaZlibTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
        install(EXPORT BrasaZlibTargets FILE ZLIBTargets.cmake NAMESPACE ZLIB:: DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/ZLIB")
        file(WRITE "${zlib_BINARY_DIR}/ZLIBConfig.cmake"
            "include(\"\${CMAKE_CURRENT_LIST_DIR}/ZLIBTargets.cmake\")\nset(ZLIB_VERSION 1.3.1)\n"
        )
        write_basic_package_version_file("${zlib_BINARY_DIR}/ZLIBConfigVersion.cmake" VERSION 1.3.1 COMPATIBILITY ExactVersion)
        install(
            FILES "${zlib_BINARY_DIR}/ZLIBConfig.cmake" "${zlib_BINARY_DIR}/ZLIBConfigVersion.cmake"
            DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/ZLIB"
        )
        install(FILES "${zlib_SOURCE_DIR}/zlib.h" "${zlib_BINARY_DIR}/zconf.h" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
        install(FILES "${zlib_SOURCE_DIR}/zlib.h" DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/zlib")
    endif()
endfunction()

brasa_declare_external(cpptrace
    TARGET cpptrace::cpptrace
    PACKAGE cpptrace
    VERSION 1.0.4
    CONFIGURE_FUNCTION brasa_fetch_cpptrace
)
