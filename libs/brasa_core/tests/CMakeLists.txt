enable_language(C)

brasa_add_tests(core SOURCES
    c_allocator_test.cpp
    c_allocator_check.c
    c_views_test.cpp
    c_views_check.c
    ../brasa_core/failure.test.cpp
    ../brasa_core/failure_release.test.cpp
    ../brasa_core/relocatable.test.cpp
    ../brasa_core/optional.test.cpp
    ../brasa_core/span.test.cpp
    ../brasa_core/std_interop.test.cpp
    ../brasa_core/string_view.test.cpp
    ../brasa_core/unique.test.cpp
    ../brasa_core/hash/fnv.test.cpp
    ../brasa_core/type/enum_name.test.cpp
    ../brasa_core/type/type_id.test.cpp
    ../brasa_core/type/type_name.test.cpp
    ../brasa_core/memory/allocator.test.cpp
    ../brasa_core/memory/counting_allocator.test.cpp
    ../brasa_core/memory/create.test.cpp
    ../brasa_core/memory/scratch_arena.test.cpp
    ../brasa_core/memory/std_adapter.test.cpp
)

if("address" IN_LIST BRASA_SANITIZERS)
    target_compile_definitions(brasa_core_tests PRIVATE BRASA_TEST_ADDRESS_SANITIZER)
endif()
