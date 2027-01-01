#include <brasa_core/c/span.h>
#include <brasa_core/c/string_view.h>

#include <stddef.h>
#include <stdint.h>

_Static_assert(offsetof(brasa_span_t, data) == 0, "span data offset");
_Static_assert(offsetof(brasa_span_t, count) == sizeof(void*), "span count offset");
_Static_assert(sizeof(brasa_span_t) == 2 * sizeof(void*), "span size");
_Static_assert(_Alignof(brasa_span_t) == _Alignof(void*), "span alignment");
_Static_assert(offsetof(brasa_string_view_t, data) == 0, "string view data offset");
_Static_assert(offsetof(brasa_string_view_t, size) == sizeof(void*), "string view size offset");
_Static_assert(sizeof(brasa_string_view_t) == 2 * sizeof(void*), "string view size");
_Static_assert(_Alignof(brasa_string_view_t) == _Alignof(void*), "string view alignment");

int brasa_test_sum(brasa_span_t values) {
    const int* data = (const int*)values.data;
    int total = 0;
    uint32_t index;
    for (index = 0; index < values.count; ++index)
        total += data[index];
    return total;
}

brasa_string_view_t brasa_test_text(void) {
    brasa_string_view_t text = {"brasa", 5};
    return text;
}

brasa_string_view_t brasa_test_view_of(const char* text) {
    return brasa_text(text);
}
