#include <brasa_core/c/vector.h>

#include <stddef.h>

_Static_assert(offsetof(brasa_vector_t, data) == 0, "vector data offset");
_Static_assert(offsetof(brasa_vector_t, count) == sizeof(void*), "vector count offset");
_Static_assert(offsetof(brasa_vector_t, capacity) == sizeof(void*) + 4, "vector capacity offset");
_Static_assert(offsetof(brasa_vector_t, allocator) == sizeof(void*) + 8, "vector allocator offset");
_Static_assert(sizeof(brasa_vector_t) == 2 * sizeof(void*) + 8, "vector size");
_Static_assert(offsetof(brasa_element_ops_t, size) == 0, "element size offset");
_Static_assert(offsetof(brasa_element_ops_t, alignment) == 4, "element alignment offset");
_Static_assert(offsetof(brasa_element_ops_t, flags) == 8, "element flags offset");

static const brasa_element_ops_t int_ops = {
    sizeof(int),
    _Alignof(int),
    BRASA_ELEMENT_ZERO_CONSTRUCT | BRASA_ELEMENT_NO_DESTRUCTOR | BRASA_ELEMENT_BITWISE_COPY,
    NULL,
    NULL,
    NULL,
    NULL,
};

brasa_vector_t brasa_test_c_numbers(int count) {
    brasa_vector_t numbers = {0};
    int index;
    for (index = 0; index < count; ++index)
        *(int*)brasa_vector_push(&numbers, &int_ops) = index;
    return numbers;
}
