include_guard(GLOBAL)

# Opt into these settings through a Brasa development preset. All are off by default and none is exported as a usage requirement.

if(BRASA_DEVELOPMENT AND MSVC)
    # Read the localized `/showIncludes` prefix as UTF-8 so Ninja can recognize header dependencies.
    set(probe "${BRASA_BINARY_DIR}/compiler/include_prefix")
    file(MAKE_DIRECTORY "${BRASA_BINARY_DIR}/compiler")
    file(WRITE "${probe}.cpp" "#include <stddef.h>\n")
    execute_process(
        COMMAND "${CMAKE_CXX_COMPILER}" /nologo /showIncludes /c "${probe}.cpp" "/Fo${probe}.obj"
        OUTPUT_VARIABLE probe_output
        ERROR_VARIABLE probe_error
        RESULT_VARIABLE probe_result
        ENCODING UTF-8
    )
    string(REGEX MATCH "(^|\n)([^:\r\n]*:[^:\r\n]*: )" probe_match "${probe_output}")
    if(NOT probe_result EQUAL 0 OR NOT probe_match)
        message(FATAL_ERROR "Brasa: MSVC include prefix probe failed: ${probe_output}${probe_error}")
    endif()

    set(CMAKE_CL_SHOWINCLUDES_PREFIX "${CMAKE_MATCH_2}")
    if(NOT CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
        set(CMAKE_CL_SHOWINCLUDES_PREFIX "${CMAKE_CL_SHOWINCLUDES_PREFIX}" PARENT_SCOPE)
    endif()
endif()

# Set `BRASA_SANITIZERS` to instrument Brasa and dependencies built in its directory tree.
# Reused targets keep their own flags, so this setting cannot instrument their code.
foreach(sanitizer IN LISTS BRASA_SANITIZERS)
    if(NOT sanitizer MATCHES "^(address|undefined)$")
        message(FATAL_ERROR "Brasa: unsupported sanitizer '${sanitizer}'")
    endif()

    if(NOT MSVC)
        add_compile_options("-fsanitize=${sanitizer}")
        add_link_options("-fsanitize=${sanitizer}")
    elseif(sanitizer STREQUAL "address")
        add_compile_options(/fsanitize=address)
        add_link_options(/INCREMENTAL:NO /INFERASANLIBS)
    else()
        message(FATAL_ERROR "Brasa: MSVC supports only the address sanitizer")
    endif()
endforeach()

if(BRASA_SANITIZERS AND NOT MSVC)
    add_compile_options(-fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fno-omit-frame-pointer -fno-sanitize-recover=all)
endif()

if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND "undefined" IN_LIST BRASA_SANITIZERS)
    execute_process(
        COMMAND "${CMAKE_CXX_COMPILER}" --print-resource-dir
        OUTPUT_VARIABLE clang_resource_dir
        OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY
    )
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(clang_arch x86_64)
    else()
        set(clang_arch i386)
    endif()

    set(ubsan_runtime "${clang_resource_dir}/lib/windows/clang_rt.ubsan_standalone-${clang_arch}.lib")
    if(NOT EXISTS "${ubsan_runtime}")
        message(FATAL_ERROR "Brasa: Clang UBSan runtime not found: ${ubsan_runtime}")
    endif()

    # Link only the standalone UBSan runtime because the driver's C++ archive has a different MSVC runtime ABI.
    add_link_options(
        "${ubsan_runtime}"
        "LINKER:/NODEFAULTLIB:clang_rt.ubsan_standalone-${clang_arch}.lib"
        "LINKER:/NODEFAULTLIB:clang_rt.ubsan_standalone_cxx-${clang_arch}.lib"
    )
endif()

# Keeps warnings from `BRASA_DEVELOPMENT` and the exception and RTTI settings from `BRASA_DISABLE_EXCEPTIONS` private to the target.
# Applying flags directly avoids exporting a development settings target when Brasa is built as a static library.
function(brasa_apply_development target)
    if(BRASA_DISABLE_EXCEPTIONS)
        if(MSVC)
            target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/EHs-c-;/GR->")
        else()
            target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti>")
        endif()

        # The MSVC standard library needs an explicit switch even when the compiler already disables exceptions.
        if(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
            target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
        endif()
    endif()

    if(NOT BRASA_DEVELOPMENT)
        return()
    endif()

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX)
        return()
    endif()

    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)

    # `ERR_TRY` and `BENCHMARK` use `__COUNTER__`, which `-Wpedantic` reports as an extension starting with Clang 22.
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 22)
        target_compile_options(${target} PRIVATE -Wno-c2y-extensions)
    endif()
endfunction()
