#ifndef BRASA_CORE_C_STRING_H
#define BRASA_CORE_C_STRING_H

/**
 * @file string.h
 * @brief Creates and changes UTF-8 text that grows as needed.
 *
 * `string` cannot be `NULL`. It belongs to the caller, and the functions use this pointer only during the call.
 * `text` is copied, so it only has to be valid during the call. It can be a part of the string itself.
 *
 * The functions that can allocate return `false` on failure and leave the string unchanged.
 */

#include <brasa_core/c/allocator.h>
#include <brasa_core/c/string_view.h>
#include <brasa_core/export.h>

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// @brief Holds UTF-8 text that grows as needed.
///
/// A string whose bytes are all zero is empty and uses the default allocator, as in `brasa_string_t string = {0};`.
/// To use another allocator, set `allocator` before the first allocation. It must stay valid until the string is reset.
///
/// `data` points to `size` bytes of text followed by a null terminator, or is `NULL` if nothing was allocated.
/// `capacity` is the size of the block in bytes. It includes the terminator, but `size` does not.
/// The string owns the block. Free it with `brasa_string_reset()`.
///
/// `brasa::String` has the same layout. Convert with its `raw()` and `from_raw()`.
///
/// @warning Assigning the struct does not copy the text, and both structs then point to the same block.
/// To copy the text, use `brasa_string_assign()`.
typedef struct brasa_string_t {
    char* data;
    uint32_t size;
    uint32_t capacity;
    brasa_allocator_t* allocator;
} brasa_string_t;

/// @brief Replaces the text with a copy of `text`.
///
/// @return `false` if the allocation fails.
/// @note Invalidates: pointers to the text.
BRASA_CORE_API bool brasa_string_assign(brasa_string_t* string, brasa_string_view_t text);

/// @brief Adds a copy of `text` at the end.
///
/// @return `false` if the allocation fails.
/// @note Invalidates: pointers to the text, if the capacity changes.
BRASA_CORE_API bool brasa_string_append(brasa_string_t* string, brasa_string_view_t text);

/// @brief Makes room for a text of at least `size` bytes in total, without counting the null terminator.
///
/// Does nothing if the string already has that room.
///
/// @return `false` if the allocation fails.
/// @note Invalidates: pointers to the text, if the capacity changes.
BRASA_CORE_API bool brasa_string_reserve(brasa_string_t* string, uint32_t size);

/// @brief Removes the text but keeps the capacity.
BRASA_CORE_API void brasa_string_clear(brasa_string_t* string);

/// @brief Removes the text and frees the memory.
///
/// The string is left empty, keeps its allocator and can be used again.
BRASA_CORE_API void brasa_string_reset(brasa_string_t* string);

/// @brief Returns the text with a null terminator.
///
/// If the text contains null characters, a function that expects a C string stops at the first one.
///
/// @return The text, which belongs to the string and stays valid until the string changes. Never `NULL`, even if nothing was allocated.
BRASA_CORE_API const char* brasa_string_c_str(const brasa_string_t* string);

#ifdef __cplusplus
}
#endif

#endif
