#ifndef BRASA_ERROR_C_ERROR_H
#define BRASA_ERROR_C_ERROR_H

/**
 * @file error.h
 * @brief Lets C code receive, read and free the errors created by C++ libraries.
 *
 * A zeroed `brasa_error` means success. The functions that read an error return zero, an empty text or `NULL` for a success.
 *
 * The caller owns each `brasa_error` that a function returns by value, and must free it with `brasa_error_reset()`.
 * Reset it before unloading the module that created the error or the one that defines its domain.
 *
 * Every `error` parameter must point to an initialized `brasa_error` and cannot be `NULL`. The pointer is used only during the call.
 *
 * C++ modules that exchange errors must use the same toolchain and the same standard library.
 */

#include <brasa_core/c/string_view.h>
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

/// @brief Holds the key and the value of a field.
///
/// The texts belong to the error and are valid until it is reset or taken.
typedef struct brasa_error_field {
    brasa_string_view_t key;
    brasa_string_view_t value;
} brasa_error_field;

/// @brief Holds the source location where an error was created.
///
/// `file` and `function` are null-terminated strings, or `NULL` if there is no location.
/// They belong to the module that created the error and are valid while that module is loaded.
typedef struct brasa_error_origin {
    const char* file;
    const char* function;
    uint32_t line;
} brasa_error_origin;

/// @brief Domain ID of an error that represents a contained fault.
///
/// Its code is a `brasa_error_fault_kind`, and its cause is the original error.
#define BRASA_ERROR_FAULT_KIND_DOMAIN UINT64_C(0xcb30ea25cb4c7db9)

/// @brief Domain ID of an error created by `brasa::err::panic()`.
///
/// Its code is a `brasa_error_fault_code`.
#define BRASA_ERROR_FAULT_CODE_DOMAIN UINT64_C(0xb4f40ee4c01d4a4a)

/// @brief Domain ID of an error created by a failed assert.
///
/// Its code is a `brasa_error_assert_code`.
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

/// @brief Returns `true` if `error` holds a failure, or `false` if it is a success.
BRASA_ERROR_API bool brasa_error_failed(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Returns the domain ID, or zero for a success.
BRASA_ERROR_API uint64_t brasa_error_domain(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Returns the name of the domain, or an empty text for a success.
///
/// The text belongs to the module that defines the domain and is valid while that module is loaded.
BRASA_ERROR_API brasa_string_view_t brasa_error_domain_name(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Returns the code, or zero for a success.
///
/// Zero can also be the code of a failure. Use `brasa_error_failed()` to check for a failure.
BRASA_ERROR_API uint32_t brasa_error_code(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Returns the name of the code, or an empty text if the name is unknown.
///
/// The text belongs to the module that defines the domain and is valid while that module is loaded.
BRASA_ERROR_API brasa_string_view_t brasa_error_code_name(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Returns the message, or an empty text if there is none.
///
/// The text belongs to `error` and is valid until `error` is reset or taken.
BRASA_ERROR_API brasa_string_view_t brasa_error_message(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Returns the source location where the error was created.
///
/// Its strings belong to the module that created the error and are valid while that module is loaded.
BRASA_ERROR_API brasa_error_origin brasa_error_origin_of(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Returns the number of fields, or zero for a success.
BRASA_ERROR_API size_t brasa_error_field_count(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Returns one of the fields, which are in the order in which they were added.
///
/// The texts of the field belong to `error` and are valid until `error` is reset or taken.
///
/// @return The field. For a success, both texts are empty, whatever the `index`.
/// @pre If `error` holds a failure, `index` is less than `brasa_error_field_count(error)`. Otherwise, the process is terminated.
BRASA_ERROR_API brasa_error_field brasa_error_field_at(const brasa_error* error, size_t index) BRASA_ERROR_NOEXCEPT;

/// @brief Returns the stack captured when the error was created, as return addresses from newest to oldest.
///
/// @param error The error to read.
/// @param count Receives the number of addresses, which is zero if there is no captured stack. Cannot be `NULL`.
/// @return The addresses, or `NULL` if there is no captured stack. They belong to `error` and are valid until it is reset or taken.
BRASA_ERROR_API const uintptr_t* brasa_error_frames(const brasa_error* error, size_t* count) BRASA_ERROR_NOEXCEPT;

/// @brief Returns the immediate cause of the error.
///
/// @return The cause, or `NULL` if there is none. It belongs to `error` and is valid until `error` is reset or taken.
/// @warning Do not pass the cause to `brasa_error_reset()` or `brasa_error_take()`. It is freed together with `error`.
BRASA_ERROR_API const brasa_error* brasa_error_cause(const brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Writes a readable text that describes the error and its causes.
///
/// To find the size of the text before allocating a buffer, pass `NULL` and zero.
///
/// @param error The error to describe. The text of a success is empty.
/// @param buffer Receives the text, truncated if it does not fit, and a null terminator. Can be `NULL` if `size` is zero.
/// @param size Size of `buffer` in bytes, including the terminator. If zero, nothing is written.
/// @return Size of the whole text in bytes, without the terminator. If it is `size` or more, the text was truncated.
/// @pre `buffer` has room for `size` bytes.
BRASA_ERROR_API size_t brasa_error_describe(const brasa_error* error, char* buffer, size_t size) BRASA_ERROR_NOEXCEPT;

/// @brief Moves the error out of `error`, which is left as a success.
///
/// Copying the struct with `=` instead leaves two structs that refer to the same memory, and only one of them can be reset.
///
/// @return The error, which the caller must free with `brasa_error_reset()`.
/// @pre `error` was not returned by `brasa_error_cause()`.
/// @note Invalidates: the message, fields, stack and causes obtained from `error`.
BRASA_ERROR_API brasa_error brasa_error_take(brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Frees the memory of the error and leaves it as a success.
///
/// Does nothing for a success, so an error can be reset more than once.
///
/// @pre `error` was not returned by `brasa_error_cause()`.
/// @note Invalidates: the message, fields, stack and causes obtained from `error`.
BRASA_ERROR_API void brasa_error_reset(brasa_error* error) BRASA_ERROR_NOEXCEPT;

/// @brief Evaluates an expression that returns a `brasa_error` and, if it fails, returns the error from the enclosing function.
///
/// The enclosing function must also return a `brasa_error`. The expression is evaluated once.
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
