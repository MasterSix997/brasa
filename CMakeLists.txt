cmake_minimum_required(VERSION 3.28)
project(Brasa VERSION 0.1.0 LANGUAGES CXX)

set(BRASA_DEVELOPMENT_VERSION "0.1.0-dev")
set(BRASA_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(BRASA_BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}")

include("${BRASA_SOURCE_DIR}/cmake/internal/BrasaModules.cmake")
brasa_initialize()

include("${BRASA_SOURCE_DIR}/cmake/BrasaOptions.cmake")
include("${BRASA_SOURCE_DIR}/cmake/internal/BrasaResolve.cmake")
include("${BRASA_SOURCE_DIR}/cmake/internal/BrasaDependencies.cmake")
include("${BRASA_SOURCE_DIR}/cmake/internal/BrasaInstall.cmake")
include("${BRASA_SOURCE_DIR}/cmake/BrasaCatalog.cmake")

brasa_resolve()

if(NOT BRASA_BUILD_ID)
    string(RANDOM LENGTH 32 ALPHABET 0123456789abcdef build_id)
    set(BRASA_BUILD_ID "${build_id}" CACHE INTERNAL "Brasa build identity")
endif()

if(BRASA_BUILD_TESTS)
    enable_testing()
endif()

brasa_acquire_dependencies()

get_property(modules GLOBAL PROPERTY BRASA_ORDER)

foreach(module IN LISTS modules)
    get_property(source GLOBAL PROPERTY BRASA_MODULE_${module}_SOURCE)
    add_subdirectory("${source}" "${BRASA_BINARY_DIR}/libs/${module}")
    get_property(applied GLOBAL PROPERTY BRASA_MODULE_${module}_APPLIED)
    if(NOT applied)
        message(FATAL_ERROR "Brasa ${module}: missing materialization")
    endif()
endforeach()

if(BRASA_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(BRASA_INSTALL)
    brasa_install_router()
endif()

brasa_resolution_report()
