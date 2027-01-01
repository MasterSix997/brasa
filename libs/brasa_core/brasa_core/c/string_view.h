#ifndef BRASA_CORE_C_STRING_VIEW_H
#define BRASA_CORE_C_STRING_VIEW_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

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

/// @brief Refers to the text of a C string, without its null terminator.
///
/// The text is not copied. Use it to pass a string literal as an argument, as in `brasa_name(brasa_text("Player"))`.
///
/// @param text A null-terminated string, or `NULL` for an empty view.
/// @pre The text has at most `UINT32_MAX` bytes.
/// @note Cost: reads the whole text to find its size.
static inline brasa_string_view_t brasa_text(const char* text) {
    brasa_string_view_t view;
    view.data = text;
    view.size = 0;
    while (text != NULL && text[view.size] != '\0')
        ++view.size;

    return view;
}

#ifdef __cplusplus
}
#endif

#endif
