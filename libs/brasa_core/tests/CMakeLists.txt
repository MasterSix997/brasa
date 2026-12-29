enable_language(C)

brasa_add_tests(core SOURCES
    c_allocator_test.cpp
    c_allocator_check.c
    ../brasa_core/failure.test.cpp
    ../brasa_core/failure_release.test.cpp
    ../brasa_core/relocatable.test.cpp
    ../brasa_core/unique.test.cpp
    ../brasa_core/memory/allocator.test.cpp
    ../brasa_core/memory/counting_allocator.test.cpp
    ../brasa_core/memory/create.test.cpp
    ../brasa_core/memory/scratch_arena.test.cpp
    ../brasa_core/memory/std_adapter.test.cpp
)

if("address" IN_LIST BRASA_SANITIZERS)
    target_compile_definitions(brasa_core_tests PRIVATE BRASA_TEST_ADDRESS_SANITIZER)
endif()
