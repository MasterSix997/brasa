#include "c_api_producer.h"

_Static_assert(sizeof(brasa_error) >= 5 * sizeof(void*), "C error storage capacity");
_Static_assert(sizeof(brasa_error) >= sizeof(brasa_error_data), "C error data capacity");
_Static_assert(offsetof(brasa_error, data) == 0, "C error data offset");
_Static_assert(BRASA_ERROR_C_ABI_VERSION == 1u, "C error ABI version");

brasa_error brasa_error_test_c_try(bool fail, int* calls, int* out) {
    ++*calls;
    BRASA_ERROR_TRY(fail ? brasa_error_test_produce() : (brasa_error){0});
    *out = 42;
    return (brasa_error){0};
}

brasa_error brasa_error_test_c_relocate(brasa_error error) {
    brasa_error copy = error;
    return copy;
}
