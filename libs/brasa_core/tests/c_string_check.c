#include <brasa_core/c/name.h>
#include <brasa_core/c/string.h>
#include <brasa_core/c/string_view.h>

#include <stddef.h>

_Static_assert(offsetof(brasa_string_t, data) == 0, "string data offset");
_Static_assert(offsetof(brasa_string_t, size) == sizeof(void*), "string size offset");
_Static_assert(offsetof(brasa_string_t, capacity) == sizeof(void*) + 4, "string capacity offset");
_Static_assert(offsetof(brasa_string_t, allocator) == sizeof(void*) + 8, "string allocator offset");
_Static_assert(sizeof(brasa_string_t) == 2 * sizeof(void*) + 8, "string size");
_Static_assert(sizeof(brasa_name_t) == 8, "name size");

brasa_string_t brasa_test_c_greeting(void) {
    const brasa_string_view_t first = {"hello", 5};
    const brasa_string_view_t second = {", world", 7};
    brasa_string_t string = {0};
    if (brasa_string_assign(&string, first))
        (void)brasa_string_append(&string, second);
    return string;
}
