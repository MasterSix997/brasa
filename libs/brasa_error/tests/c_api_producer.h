#pragma once

#include <brasa_core/export.h>
#include <brasa_error/c/error.h>

#include <stdint.h>

#if defined(BRASA_ERROR_TEST_PRODUCER_BUILD)
#define BRASA_ERROR_TEST_API BRASA_EXPORT_API
#else
#define BRASA_ERROR_TEST_API BRASA_IMPORT_API
#endif

#define BRASA_ERROR_TEST_DOMAIN UINT64_C(0xeb151d6c15e6717c)

#ifdef __cplusplus
extern "C" {
BRASA_ERROR_TEST_API brasa_error brasa_error_test_produce(void) noexcept;
#else
BRASA_ERROR_TEST_API brasa_error brasa_error_test_produce(void);
#endif

#ifdef __cplusplus
}
#endif

#if defined(__cplusplus) && defined(BRASA_ERROR_FAULT)
BRASA_ERROR_TEST_API void brasa_error_test_raise(int* destroyed, bool* after_raise);
#endif
