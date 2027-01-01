#ifndef BRASA_CORE_C_NAME_H
#define BRASA_CORE_C_NAME_H

#include <brasa_core/c/string_view.h>
#include <brasa_core/export.h>

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// @brief Identifies a name by the 64-bit hash of its text.
///
/// Zero means no name.
/// The value depends only on the text, so it is the same on every platform and can be saved to a file.
/// In C++, `brasa::Name` holds the same value. Convert with its `hash()` and `from_hash()`.
typedef uint64_t brasa_name_t;

/// @brief Returns the name of `text`, or zero if `text` is empty.
///
/// `text` is used only during the call.
BRASA_CORE_API brasa_name_t brasa_name(brasa_string_view_t text);

#ifdef __cplusplus
}
#endif

#endif
