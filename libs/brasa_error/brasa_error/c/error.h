#ifndef BRASA_ERROR_C_ERROR_H
#define BRASA_ERROR_C_ERROR_H

/**
 * @file error.h
 * @brief Transfers owned failures across C boundaries and inspects their borrowed diagnostics.
 * Every error parameter borrows a non-NULL initialized error for the duration of its call.
 * Reads of a success value return zero, empty strings or NULL.
 * C++ modules sharing this library must use the same toolchain and standard library.
 */

#include <brasa_error/detail/storage.h>
#include <brasa_error/export.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
#define BRASA_ERROR_NOEXCEPT noexcept
extern "C" {
#else
#define BRASA_ERROR_NOEXCEPT
#endif

/// @brief Borrows bytes without requiring a trailing null character.
/// data may be NULL when size is zero. The producing API defines its lifetime.
typedef struct brasa_str {
    const char* data;
    size_t size;
} brasa_str;

/// @brief Borrows a field's key and value until its owning error is reset or taken.
typedef struct brasa_error_field {
    brasa_str key;
    brasa_str value;
} brasa_error_field;

/// @brief Borrows null-terminated source names while their defining module remains loaded.
/// Names may be NULL when no source is recorded.
typedef struct brasa_error_origin {
    const char* file;
    const char* function;
    uint32_t line;
} brasa_error_origin;

#define BRASA_ERROR_C_ABI_VERSION 1u
#define BRASA_ERROR_FAULT_KIND_DOMAIN UINT64_C(0xcb30ea25cb4c7db9)
#define BRASA_ERROR_FAULT_CODE_DOMAIN UINT64_C(0xb4f40ee4c01d4a4a)
#define BRASA_ERROR_ASSERT_CODE_DOMAIN UINT64_C(0x1b12fb3e52c55444)

typedef enum brasa_error_fault_kind {
    BRASA_ERROR_FAULT_PRECONDITION = 0,
    BRASA_ERROR_FAULT_POSTCONDITION = 1,
    BRASA_ERROR_FAULT_INVARIANT = 2,
    BRASA_ERROR_FAULT_UNREACHABLE = 3,
    BRASA_ERROR_FAULT_DEBUG_CHECK = 4,
    BRASA_ERROR_FAULT_INTEGRITY = 5,
    BRASA_ERROR_FAULT_UNHANDLED_ERROR = 6,
    BRASA_ERROR_FAULT_RAISED = 7,
    BRASA_ERROR_FAULT_PANIC = 8
} brasa_error_fault_kind;

typedef enum brasa_error_fault_code { BRASA_ERROR_FAULT_CODE_PANIC = 0 } brasa_error_fault_code;
typedef enum brasa_error_assert_code { BRASA_ERROR_ASSERT_FAILED = 0, BRASA_ERROR_ASSERT_UNREACHABLE = 1 } brasa_error_assert_code;

/// @brief Identifies the record layout expected by the loaded library.
BRASA_ERROR_API uint32_t brasa_error_c_abi_version(void) BRASA_ERROR_NOEXCEPT;

/// @brief Inspects an error borrowed for the call without taking ownership.
BRASA_ERROR_API bool brasa_error_failed(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Reads the domain ID from an error borrowed for the call.
BRASA_ERROR_API uint64_t brasa_error_domain(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Borrows the domain name from an error borrowed for the call. The name lives with the domain module.
BRASA_ERROR_API brasa_str brasa_error_domain_name(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Reads the code from an error borrowed for the call.
BRASA_ERROR_API uint32_t brasa_error_code(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Borrows the code name from an error borrowed for the call. The name lives with the domain module.
BRASA_ERROR_API brasa_str brasa_error_code_name(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Borrows the message until the owning error is reset or taken. The input is borrowed for the call.
BRASA_ERROR_API brasa_str brasa_error_message(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Borrows source names while their defining module remains loaded. The input is borrowed for the call.
BRASA_ERROR_API brasa_error_origin brasa_error_origin_of(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Reads the field count from an error borrowed for the call.
BRASA_ERROR_API size_t brasa_error_field_count(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Borrows a field until the owning error is reset or taken. The input is borrowed for the call.
/// @pre For a failure, index is less than brasa_error_field_count(error). A violation terminates at the C boundary.
BRASA_ERROR_API brasa_error_field brasa_error_field_at(const brasa_error* error, size_t index) BRASA_ERROR_NOEXCEPT;

/// @brief Borrows return addresses, newest first, until the owner is reset or taken. Returns NULL and writes zero when absent.
/// The error and count storage are borrowed for the call. The count pointer must be non-NULL and writable.
BRASA_ERROR_API const uintptr_t* brasa_error_frames(const brasa_error* error, size_t* count) BRASA_ERROR_NOEXCEPT;

/// @brief Borrows the immediate cause until the owner is reset or taken. Returns NULL when absent.
/// The input is borrowed for the call. Never reset or take the returned cause.
BRASA_ERROR_API const brasa_error* brasa_error_cause(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Writes a null-terminated description, truncating it to fit the caller's buffer.
/// The input error and output buffer are borrowed for the call.
/// @return The full description length, excluding the terminator. A zero size writes nothing.
/// @pre buffer points to size writable bytes, or size is zero and buffer may be NULL.
BRASA_ERROR_API size_t brasa_error_describe(const brasa_error* error, char* buffer, size_t size) BRASA_ERROR_NOEXCEPT;

/// @brief Transfers ownership out of the error borrowed for this call and zeroes the source.
/// @pre error owns its failure. A borrowed cause must not be taken.
/// @note Invalidates: diagnostics borrowed from the source.
BRASA_ERROR_API brasa_error brasa_error_take(brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Frees the payload and zeroes the error borrowed for this call. Does nothing for success.
/// @pre error owns its failure. A borrowed cause must not be reset.
/// @note Invalidates: diagnostics borrowed from the source.
BRASA_ERROR_API void brasa_error_reset(brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Evaluates expr once and returns its owned failure from the enclosing C function.
#define BRASA_ERROR_TRY(expr) \
    do { \
        brasa_error brasa_error_try_value_ = (expr); \
        if (brasa_error_failed(&brasa_error_try_value_)) \
            return brasa_error_take(&brasa_error_try_value_); \
    } while (0)

#ifdef __cplusplus
}
#endif

#undef BRASA_ERROR_NOEXCEPT
#endif
