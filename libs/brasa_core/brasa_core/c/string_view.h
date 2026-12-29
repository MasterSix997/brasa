#ifndef BRASA_CORE_C_STRING_VIEW_H
#define BRASA_CORE_C_STRING_VIEW_H

#include <stdint.h>

/// @brief Refers to UTF-8 text without owning it.
///
/// `size` is in bytes, not code points. The text is not validated.
/// A zeroed `brasa_string_view_t` is empty. `data` can be `NULL` only if `size` is zero.
///
/// The text keeps its original owner, which must keep it valid while the view is used.
///
/// In C++, `brasa::StringView` has the same layout and converts to and from this type with `std::bit_cast`.
///
/// @warning `data` is not null-terminated in general. Do not pass it to a function that expects a C string, such as `strlen()`.
typedef struct brasa_string_view_t {
    const char* data;
    uint32_t size;
} brasa_string_view_t;

#endif
