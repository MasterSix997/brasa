add_library(brasa_core STATIC)

target_sources(brasa_core PRIVATE
    brasa_core/brasa_core.cpp
    brasa_core/failure.cpp
    brasa_core/memory/allocator.cpp
    brasa_core/memory/counting_allocator.cpp
    brasa_core/memory/scratch_arena.cpp
    brasa_core/container/detail/hash_table.cpp
    brasa_core/name.cpp
    brasa_core/std_format.cpp
    brasa_core/string.cpp
    brasa_core/string_view.cpp
    brasa_core/vector.cpp
)

target_sources(brasa_core PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        brasa_core/algorithm.hpp
        brasa_core/callback.hpp
        brasa_core/export.h
        brasa_core/failure.hpp
        brasa_core/function_ref.hpp
        brasa_core/optional.hpp
        brasa_core/span.hpp
        brasa_core/std_format.hpp
        brasa_core/std_interop.hpp
        brasa_core/unique.hpp
        brasa_core/string_view.hpp
        brasa_core/string.hpp
        brasa_core/fixed_string.hpp
        brasa_core/hash_map.hpp
        brasa_core/hash_set.hpp
        brasa_core/name.hpp
        brasa_core/name_table.hpp
        brasa_core/vector.hpp
        brasa_core/fixed_vector.hpp
        brasa_core/inline_vector.hpp

        brasa_core/c/allocator.h
        brasa_core/c/name.h
        brasa_core/c/span.h
        brasa_core/c/string.h
        brasa_core/c/string_view.h
        brasa_core/c/vector.h

        brasa_core/container/element_ops.hpp
        brasa_core/container/detail/hash_table.hpp
        brasa_core/container/detail/hash_table_data.hpp
        brasa_core/container/detail/sort.hpp
        brasa_core/container/detail/vector_base.hpp
        brasa_core/container/detail/vector_buffer.hpp

        brasa_core/hash/default_hash.hpp
        brasa_core/hash/fnv.hpp

        brasa_core/memory/allocator.hpp
        brasa_core/memory/counting_allocator.hpp
        brasa_core/memory/create.hpp
        brasa_core/memory/scratch_arena.hpp
        brasa_core/memory/std_adapter.hpp
        brasa_core/memory/detail/bytes.hpp

        brasa_core/meta/type_list.hpp

        brasa_core/text/detail/text.hpp

        brasa_core/type/enum_name.hpp
        brasa_core/type/relocatable.hpp
        brasa_core/type/type_id.hpp
        brasa_core/type/type_name.hpp
        brasa_core/type/detail/callable.hpp
        brasa_core/type/detail/signature.hpp
)

target_compile_definitions(brasa_core PUBLIC BRASA_CORE_STATIC_DEFINE)

brasa_apply_module(core)
