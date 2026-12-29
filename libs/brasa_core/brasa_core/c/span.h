#ifndef BRASA_CORE_C_SPAN_H
#define BRASA_CORE_C_SPAN_H

#include <stdint.h>

/// @brief Refers to a contiguous sequence of elements without owning them.
///
/// `count` is the number of elements, not bytes. The element type is not stored, so the caller and the function must agree on it.
/// A zeroed `brasa_span_t` is empty. `data` can be `NULL` only if `count` is zero.
///
/// The elements keep their original owner, which must keep them valid while the span is used.
///
/// In C++, `brasa::Span<T>` has the same layout and converts to and from this type with `std::bit_cast`.
///
/// @warning `data` is not `const`, even if the span came from a `brasa::Span<const T>`. In that case, do not write to the elements.
typedef struct brasa_span_t {
    void* data;
    uint32_t count;
} brasa_span_t;

#endif
