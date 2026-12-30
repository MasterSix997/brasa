add_library(brasa_core STATIC)

target_sources(brasa_core PRIVATE
    brasa_core/brasa_core.cpp
    brasa_core/failure.cpp
    brasa_core/memory/allocator.cpp
    brasa_core/memory/counting_allocator.cpp
    brasa_core/memory/scratch_arena.cpp
    brasa_core/string_view.cpp
)

target_sources(brasa_core PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        brasa_core/export.h
        brasa_core/failure.hpp
        brasa_core/hash/fnv.hpp
        brasa_core/meta/type_list.hpp
        brasa_core/type/type_id.hpp
        brasa_core/type/enum_name.hpp
        brasa_core/type/type_name.hpp
        brasa_core/type/detail/signature.hpp

        brasa_core/c/allocator.h
        brasa_core/c/span.h
        brasa_core/c/string_view.h

        brasa_core/relocatable.hpp
        brasa_core/optional.hpp
        brasa_core/span.hpp
        brasa_core/std_interop.hpp
        brasa_core/string_view.hpp
        brasa_core/unique.hpp
        brasa_core/memory/allocator.hpp
        brasa_core/memory/counting_allocator.hpp
        brasa_core/memory/create.hpp
        brasa_core/memory/scratch_arena.hpp
        brasa_core/memory/std_adapter.hpp
)

target_compile_definitions(brasa_core PUBLIC BRASA_CORE_STATIC_DEFINE)

brasa_apply_module(core)
