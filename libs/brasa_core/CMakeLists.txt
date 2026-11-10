add_library(brasa_core STATIC)

target_sources(brasa_core PRIVATE
    brasa_core/brasa_core.cpp
    brasa_core/stacktrace/resolver.cpp
)

target_sources(brasa_core PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        brasa_core/export.h
        brasa_core/memory.hpp
        brasa_core/nameof.hpp
        brasa_core/hash/fnv.hpp
        brasa_core/meta/type_list.hpp
        brasa_core/stacktrace/another_provider.hpp
        brasa_core/stacktrace/resolver.hpp
        brasa_core/stacktrace/stack_trace.hpp
        brasa_core/type/type_id.hpp
)

target_compile_features(brasa_core PUBLIC cxx_std_20)
set_target_properties(brasa_core PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
if(BRASA_FEATURE_CORE_CPPTRACE)
    target_sources(brasa_core PRIVATE brasa_core/stacktrace/private/cpptrace_provider.hpp)
    target_compile_definitions(brasa_core PRIVATE BRASA_CPPTRACE_ENABLED)
endif()

brasa_apply_module(core)

if(BRASA_INSTALL)
    brasa_install_module(core)
endif()
