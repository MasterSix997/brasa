#include <brasa_core/c/allocator.h>

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(offsetof(brasa_allocator_t, context) == 0, "context offset");
_Static_assert(offsetof(brasa_allocator_t, allocate) == sizeof(void*), "allocate offset");
_Static_assert(offsetof(brasa_allocator_t, reallocate) == 2 * sizeof(void*), "reallocate offset");
_Static_assert(offsetof(brasa_allocator_t, deallocate) == 3 * sizeof(void*), "deallocate offset");
_Static_assert(sizeof(brasa_allocator_t) == 4 * sizeof(void*), "allocator size");
_Static_assert(_Alignof(brasa_allocator_t) == _Alignof(void*), "allocator alignment");

// The round trip and the `Unique<int>` test only request alignments that `malloc()` and `realloc()` already provide.
static void* c_allocate(void* context, size_t size, size_t alignment) {
    (void)alignment;
    ++*(int*)context;
    return malloc(size);
}

static void* c_reallocate(void* context, void* pointer, size_t old_size, size_t new_size, size_t alignment) {
    (void)context;
    (void)old_size;
    (void)alignment;
    return realloc(pointer, new_size);
}

static void c_deallocate(void* context, void* pointer, size_t size, size_t alignment) {
    (void)size;
    (void)alignment;
    --*(int*)context;
    free(pointer);
}

brasa_allocator_t brasa_test_c_allocator(int* live_blocks) {
    brasa_allocator_t allocator;
    allocator.context = live_blocks;
    allocator.allocate = c_allocate;
    allocator.reallocate = c_reallocate;
    allocator.deallocate = c_deallocate;
    return allocator;
}

int brasa_test_round_trip(const brasa_allocator_t* allocator) {
    char* text = (char*)brasa_allocate(allocator, 6, 1);
    int equal;
    memcpy(text, "brasa", 6);
    text = (char*)brasa_reallocate(allocator, text, 6, 4096, 1);
    equal = strcmp(text, "brasa") == 0;
    brasa_deallocate(allocator, text, 4096, 1);
    return equal;
}
