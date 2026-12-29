include_guard(GLOBAL)

function(brasa_initialize)
    get_property(existing GLOBAL PROPERTY BRASA_INSTANCE)
    if(existing)
        message(FATAL_ERROR "Brasa already included from ${existing}; coordinate modules before the first inclusion")
    endif()

    set_property(GLOBAL PROPERTY BRASA_INSTANCE "${CMAKE_CURRENT_SOURCE_DIR}")

    foreach(field MODULES FEATURES EXTERNALS EDGES ORDER ACTIVE_EDGES)
        set_property(GLOBAL PROPERTY BRASA_${field} "")
    endforeach()
endfunction()

function(brasa_check_arguments prefix)
    if(${prefix}_UNPARSED_ARGUMENTS OR ${prefix}_KEYWORDS_MISSING_VALUES)
        message(FATAL_ERROR "Brasa: invalid arguments: ${${prefix}_UNPARSED_ARGUMENTS}; missing values: ${${prefix}_KEYWORDS_MISSING_VALUES}")
    endif()
endfunction()

function(brasa_check_id id)
    if(NOT "${id}" MATCHES "^[a-z][a-z0-9_]*$")
        message(FATAL_ERROR "Brasa: invalid ID '${id}'")
    endif()
endfunction()

function(brasa_require kind id)
    get_property(ids GLOBAL PROPERTY BRASA_${kind})
    if(NOT "${id}" IN_LIST ids)
        message(FATAL_ERROR "Brasa: unknown ${kind} ID '${id}'")
    endif()
endfunction()

function(brasa_unique kind id)
    brasa_check_id("${id}")
    get_property(ids GLOBAL PROPERTY BRASA_${kind})
    if("${id}" IN_LIST ids)
        message(FATAL_ERROR "Brasa: duplicate ${kind} ID '${id}'")
    endif()

    set_property(GLOBAL APPEND PROPERTY BRASA_${kind} "${id}")
endfunction()

function(brasa_declare_module id)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "TARGET;PACKAGE" "")
    brasa_check_arguments(arg)

    if(id STREQUAL "all")
        message(FATAL_ERROR "Brasa: 'all' is reserved for module selection")
    endif()

    if(NOT arg_TARGET OR NOT arg_PACKAGE)
        message(FATAL_ERROR "Brasa module ${id}: TARGET and PACKAGE are required")
    endif()

    if(NOT arg_TARGET MATCHES "^[A-Za-z_][A-Za-z0-9_]*$" OR NOT arg_PACKAGE MATCHES "^[A-Za-z][A-Za-z0-9_]*$")
        message(FATAL_ERROR "Brasa module ${id}: invalid target or package name")
    endif()

    get_property(modules GLOBAL PROPERTY BRASA_MODULES)

    foreach(module IN LISTS modules)
        get_property(target GLOBAL PROPERTY BRASA_MODULE_${module}_TARGET)
        get_property(package GLOBAL PROPERTY BRASA_MODULE_${module}_PACKAGE)
        if(target STREQUAL arg_TARGET OR package STREQUAL arg_PACKAGE)
            message(FATAL_ERROR "Brasa: duplicate target or package for ${id} and ${module}")
        endif()
    endforeach()

    brasa_unique(MODULES "${id}")
    set_property(GLOBAL PROPERTY BRASA_MODULE_${id}_TARGET "${arg_TARGET}")
    set_property(GLOBAL PROPERTY BRASA_MODULE_${id}_PACKAGE "${arg_PACKAGE}")
    set_property(GLOBAL PROPERTY BRASA_MODULE_${id}_SOURCE "${CMAKE_CURRENT_LIST_DIR}")
    set_property(GLOBAL PROPERTY BRASA_MODULE_${id}_DECLARATION "${CMAKE_CURRENT_LIST_FILE}")
endfunction()

function(brasa_declare_feature id)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "DEFAULT" "")
    brasa_check_arguments(arg)

    if(NOT "${arg_DEFAULT}" MATCHES "^(ON|OFF)$")
        message(FATAL_ERROR "Brasa feature ${id}: DEFAULT must be ON or OFF")
    endif()

    brasa_unique(FEATURES "${id}")
    string(TOUPPER "${id}" upper)
    option(BRASA_FEATURE_${upper} "Enable Brasa feature ${id}" ${arg_DEFAULT})
    if(NOT "${BRASA_FEATURE_${upper}}" MATCHES "^(ON|OFF)$")
        message(FATAL_ERROR "BRASA_FEATURE_${upper} must be ON or OFF")
    endif()

    set_property(GLOBAL PROPERTY BRASA_FEATURE_${id}_OPTION BRASA_FEATURE_${upper})
endfunction()

function(brasa_declare_external id)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "TARGET;PACKAGE;VERSION;CONFIGURE_FUNCTION" "")
    brasa_check_arguments(arg)

    foreach(field TARGET PACKAGE VERSION CONFIGURE_FUNCTION)
        if(NOT arg_${field})
            message(FATAL_ERROR "Brasa external ${id}: ${field} required")
        endif()
    endforeach()

    brasa_unique(EXTERNALS "${id}")

    foreach(field TARGET PACKAGE VERSION CONFIGURE_FUNCTION)
        set_property(GLOBAL PROPERTY BRASA_EXTERNAL_${id}_${field} "${arg_${field}}")
    endforeach()
endfunction()

function(brasa_module_dependency id)
    brasa_require(MODULES "${id}")

    cmake_parse_arguments(PARSE_ARGV 1 arg "" "MODULE;EXTERNAL;SYSTEM;TARGET;SCOPE;FEATURE" "")
    brasa_check_arguments(arg)

    set(kinds "")

    foreach(kind MODULE EXTERNAL SYSTEM)
        if(arg_${kind})
            list(APPEND kinds "${kind}")
            set(destination "${arg_${kind}}")
        endif()
    endforeach()

    list(LENGTH kinds count)
    if(NOT count EQUAL 1 OR NOT "${arg_SCOPE}" MATCHES "^(PUBLIC|PRIVATE|INTERFACE)$")
        message(FATAL_ERROR "Brasa ${id}: exactly one of MODULE/EXTERNAL/SYSTEM and a valid SCOPE required")
    endif()

    list(GET kinds 0 kind)
    if(kind STREQUAL "SYSTEM")
        if(NOT arg_TARGET OR NOT destination MATCHES "^[A-Za-z][A-Za-z0-9_]*$" OR arg_TARGET MATCHES "[;$<>]")
            message(FATAL_ERROR "Brasa ${id}: SYSTEM requires a package name and TARGET")
        endif()
    else()
        brasa_check_id("${destination}")
        if(arg_TARGET)
            message(FATAL_ERROR "Brasa ${id}: TARGET only allowed with SYSTEM")
        endif()
    endif()

    if(arg_FEATURE)
        brasa_require(FEATURES "${arg_FEATURE}")
    endif()

    get_property(edges GLOBAL PROPERTY BRASA_EDGES)

    foreach(edge IN LISTS edges)
        get_property(key GLOBAL PROPERTY BRASA_EDGE_${edge}_KEY)
        if(key STREQUAL "${id}|${kind}|${destination}|${arg_FEATURE}")
            message(FATAL_ERROR "Brasa: duplicate dependency ${id} -> ${destination}")
        endif()
    endforeach()

    list(LENGTH edges edge)
    set_property(GLOBAL APPEND PROPERTY BRASA_EDGES "${edge}")
    set_property(GLOBAL PROPERTY BRASA_EDGE_${edge}_KEY "${id}|${kind}|${destination}|${arg_FEATURE}")

    foreach(field SOURCE KIND DESTINATION SCOPE FEATURE TARGET)
        if(field STREQUAL "SOURCE")
            set(value "${id}")
        elseif(field STREQUAL "KIND")
            set(value "${kind}")
        elseif(field STREQUAL "DESTINATION")
            set(value "${destination}")
        else()
            set(value "${arg_${field}}")
        endif()

        set_property(GLOBAL PROPERTY BRASA_EDGE_${edge}_${field} "${value}")
    endforeach()
endfunction()

function(brasa_edge_target edge output)
    get_property(kind GLOBAL PROPERTY BRASA_EDGE_${edge}_KIND)
    get_property(destination GLOBAL PROPERTY BRASA_EDGE_${edge}_DESTINATION)
    if(kind STREQUAL "MODULE")
        set(target "brasa::${destination}")
    elseif(kind STREQUAL "EXTERNAL")
        get_property(target GLOBAL PROPERTY BRASA_EXTERNAL_${destination}_TARGET)
    else()
        get_property(target GLOBAL PROPERTY BRASA_EDGE_${edge}_TARGET)
    endif()

    set(${output} "${target}" PARENT_SCOPE)
endfunction()

# Call once for a selected module after creating its target. This makes `brasa::<id>` available to other targets.
# Put check source lists in `tests/CMakeLists.txt` and `benchmarks/CMakeLists.txt`. Brasa adds each directory only when its option is on.
function(brasa_apply_module id)
    brasa_require(MODULES "${id}")

    get_property(order GLOBAL PROPERTY BRASA_ORDER)
    get_property(applied GLOBAL PROPERTY BRASA_MODULE_${id}_APPLIED)
    get_property(target GLOBAL PROPERTY BRASA_MODULE_${id}_TARGET)
    if(applied OR TARGET brasa::${id} OR NOT id IN_LIST order)
        message(FATAL_ERROR "Brasa ${id}: duplicate/conflicting or unselected materialization")
    endif()

    if(NOT TARGET ${target})
        message(FATAL_ERROR "Brasa ${id}: target ${target} was not created")
    endif()

    get_target_property(type ${target} TYPE)
    if(NOT type MATCHES "^(STATIC_LIBRARY|SHARED_LIBRARY|INTERFACE_LIBRARY)$")
        message(FATAL_ERROR "Brasa ${id}: unsupported target type ${type}")
    endif()

    add_library(brasa::${id} ALIAS ${target})
    set_target_properties(${target} PROPERTIES EXPORT_NAME "${id}")
    if(type STREQUAL "INTERFACE_LIBRARY")
        target_compile_features(${target} INTERFACE cxx_std_20)
    else()
        target_compile_features(${target} PUBLIC cxx_std_20)
        set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
        brasa_apply_development(${target})
    endif()

    get_property(edges GLOBAL PROPERTY BRASA_MODULE_${id}_ACTIVE_EDGES)

    foreach(edge IN LISTS edges)
        get_property(scope GLOBAL PROPERTY BRASA_EDGE_${edge}_SCOPE)
        if(type STREQUAL "INTERFACE_LIBRARY" AND NOT scope STREQUAL "INTERFACE")
            message(FATAL_ERROR "Brasa ${id}: INTERFACE library requires INTERFACE dependencies")
        endif()

        brasa_edge_target(${edge} dependency)
        if(NOT TARGET ${dependency})
            message(FATAL_ERROR "Brasa ${id}: dependency target ${dependency} is missing")
        endif()

        target_link_libraries(${target} ${scope} ${dependency})
    endforeach()

    set_property(GLOBAL PROPERTY BRASA_MODULE_${id}_APPLIED TRUE)

    if(BRASA_INSTALL)
        brasa_install_module(${id})
    endif()

    if(BRASA_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
        add_subdirectory(tests)
    endif()

    if(BRASA_BUILD_BENCHMARKS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/CMakeLists.txt")
        add_subdirectory(benchmarks)
    endif()
endfunction()
