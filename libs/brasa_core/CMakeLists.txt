add_library(brasa_core STATIC)

target_sources(brasa_core PRIVATE
    brasa_core/brasa_core.cpp
    brasa_core/failure.cpp
)

target_sources(brasa_core PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        brasa_core/export.h
        brasa_core/failure.hpp
        brasa_core/memory.hpp
        brasa_core/nameof.hpp
        brasa_core/hash/fnv.hpp
        brasa_core/meta/type_list.hpp
        brasa_core/type/type_id.hpp
)

target_compile_definitions(brasa_core PUBLIC BRASA_CORE_STATIC_DEFINE)

brasa_apply_module(core)
