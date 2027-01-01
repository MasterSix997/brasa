#pragma once

#include <brasa_core/c/vector.h>
#include <brasa_core/export.h>

#include <cstddef>
#include <cstdint>

namespace brasa::detail {
    struct ElementLayout {
        std::size_t size;
        std::size_t alignment;
    };

    template<typename T>
    inline constexpr ElementLayout ELEMENT_LAYOUT = {.size = sizeof(T), .alignment = alignof(T)};

    // These functions change the memory block of a vector and move its elements as bytes. They never construct or destroy elements.
    // They do not depend on the element type, so they are compiled once instead of once per type.
    // `required` has 64 bits so that callers can add two counts without overflow.

    /// Changes the capacity to exactly `required` elements, which can be less than the current capacity.
    ///
    /// Returns `false` and changes nothing if the allocation fails or `required` is greater than `UINT32_MAX`.
    ///
    /// @pre `required` is not zero and is at least `vector.count`.
    [[nodiscard]] BRASA_CORE_API bool try_reserve_buffer(brasa_vector_t& vector, std::uint64_t required, ElementLayout layout) noexcept;

    /// Makes room for `required` elements, plus extra room so that repeated insertions do not reallocate every time.
    ///
    /// If the larger block cannot be allocated, tries exactly `required`. Returns `false` and changes nothing if that also fails.
    ///
    /// `current` is the capacity that the extra room is based on. For an `InlineVector` with inline elements, it is the inline capacity,
    /// while `vector.capacity` is zero.
    [[nodiscard]] BRASA_CORE_API bool try_grow_buffer(
        brasa_vector_t& vector,
        std::uint64_t required,
        std::uint32_t current,
        ElementLayout layout
    ) noexcept;

    /// Like `try_reserve_buffer()`, but reports a failure as `FailureKind::OutOfMemory` through `fail()`, which does not return.
    BRASA_CORE_API void reserve_buffer(brasa_vector_t& vector, std::uint64_t required, ElementLayout layout) noexcept;
    /// Like `try_grow_buffer()`, but reports a failure as `FailureKind::OutOfMemory` through `fail()`, which does not return.
    BRASA_CORE_API void grow_buffer(brasa_vector_t& vector, std::uint64_t required, std::uint32_t current, ElementLayout layout) noexcept;

    /// Reduces the capacity to the number of elements, or frees the block if there are none.
    ///
    /// If the allocator cannot provide the smaller block, the vector does not change.
    BRASA_CORE_API void shrink_buffer(brasa_vector_t& vector, ElementLayout layout) noexcept;

    /// Frees the block and sets the capacity to zero. Does not destroy the elements or change `vector.count`.
    BRASA_CORE_API void free_buffer(brasa_vector_t& vector, ElementLayout layout) noexcept;

    /// Reports an insertion in a full `FixedVector` through `fail()`. Never returns.
    ///
    /// It is not `[[noreturn]]` because the functions in `VectorBase` have code after the call.
    /// MSVC would warn that this code is unreachable for a `FixedVector`.
    BRASA_CORE_API void fail_full_vector() noexcept;
}
