#include <brasa_core/c/vector.h>
#include <brasa_core/container/detail/vector_buffer.hpp>
#include <brasa_core/failure.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/memory/detail/bytes.hpp>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace brasa::detail {
    namespace {
        memory::Allocator& allocator_of(const brasa_vector_t& vector) noexcept {
            return memory::allocator_or_default(memory::Allocator::from_c(vector.allocator));
        }

        bool fits(std::uint64_t count, ElementLayout layout) noexcept {
            return count <= UINT32_MAX && count <= SIZE_MAX / layout.size;
        }

        // Doubling keeps the cost of each insertion constant on average. The minimum avoids several small blocks at the start.
        std::uint64_t grown_capacity(std::uint64_t required, std::uint32_t current, ElementLayout layout) noexcept {
            constexpr std::size_t LARGE_ELEMENT = 1024;
            const std::uint64_t minimum = layout.size == 1 ? 8 : layout.size <= LARGE_ELEMENT ? 4 : 1;
            const std::uint64_t doubled = std::min<std::uint64_t>(std::uint64_t{current} * 2, UINT32_MAX);
            return std::max({required, doubled, minimum});
        }

        [[noreturn]] void fail_to_grow(std::uint64_t required, ElementLayout layout) noexcept {
            const std::size_t size = required <= SIZE_MAX / layout.size ? static_cast<std::size_t>(required) * layout.size : SIZE_MAX;
            fail({.kind = FailureKind::OutOfMemory, .message = "vector cannot grow", .size = size, .alignment = layout.alignment});
        }
    }

    bool try_reserve_buffer(brasa_vector_t& vector, std::uint64_t required, ElementLayout layout) noexcept {
        if (!fits(required, layout))
            return false;

        const std::size_t old_size = std::size_t{vector.capacity} * layout.size;
        const std::size_t new_size = static_cast<std::size_t>(required) * layout.size;
        void* const block = allocator_of(vector).try_reallocate(vector.data, old_size, new_size, layout.alignment);
        if (block == nullptr)
            return false;

        vector.data = block;
        vector.capacity = static_cast<std::uint32_t>(required);
        return true;
    }

    bool try_grow_buffer(brasa_vector_t& vector, std::uint64_t required, std::uint32_t current, ElementLayout layout) noexcept {
        const std::uint64_t capacity = grown_capacity(required, current, layout);
        return try_reserve_buffer(vector, capacity, layout) || (capacity != required && try_reserve_buffer(vector, required, layout));
    }

    void reserve_buffer(brasa_vector_t& vector, std::uint64_t required, ElementLayout layout) noexcept {
        if (!try_reserve_buffer(vector, required, layout))
            fail_to_grow(required, layout);
    }

    void grow_buffer(brasa_vector_t& vector, std::uint64_t required, std::uint32_t current, ElementLayout layout) noexcept {
        if (!try_grow_buffer(vector, required, current, layout))
            fail_to_grow(required, layout);
    }

    void shrink_buffer(brasa_vector_t& vector, ElementLayout layout) noexcept {
        if (vector.count == 0)
            free_buffer(vector, layout);
        else if (vector.count < vector.capacity)
            static_cast<void>(try_reserve_buffer(vector, vector.count, layout));
    }

    void free_buffer(brasa_vector_t& vector, ElementLayout layout) noexcept {
        allocator_of(vector).deallocate(vector.data, std::size_t{vector.capacity} * layout.size, layout.alignment);
        vector.data = nullptr;
        vector.capacity = 0;
    }

    void fail_full_vector() noexcept {
        fail({.kind = FailureKind::Precondition, .message = "fixed vector is full"});
    }
}

namespace {
    using brasa::detail::ElementLayout;

    ElementLayout layout_of(const brasa_element_ops_t& ops) noexcept {
        BRASA_PRECONDITION(ops.size != 0, "element size must not be zero");
        BRASA_PRECONDITION(std::has_single_bit(ops.alignment), "element alignment must be a power of two");
        BRASA_PRECONDITION(ops.size % ops.alignment == 0, "element size must be a multiple of its alignment");
        return {.size = ops.size, .alignment = ops.alignment};
    }

    std::byte* element_at(const brasa_vector_t& vector, std::uint32_t index, const brasa_element_ops_t& ops) noexcept {
        // `data` is null in a vector without a block, but `index` is then zero, and adding zero to a null pointer is valid.
        return static_cast<std::byte*>(vector.data) + std::size_t{index} * ops.size;
    }

    void construct(void* elements, std::uint32_t count, const brasa_element_ops_t& ops) noexcept {
        if (count == 0)
            return;

        if ((ops.flags & BRASA_ELEMENT_ZERO_CONSTRUCT) != 0) {
            brasa::detail::zero_bytes(elements, std::size_t{count} * ops.size);
            return;
        }

        BRASA_PRECONDITION(ops.construct != nullptr, "the element type has no default constructor");
        ops.construct(elements, count, ops.context);
    }

    void destroy(void* elements, std::uint32_t count, const brasa_element_ops_t& ops) noexcept {
        if (count == 0 || (ops.flags & BRASA_ELEMENT_NO_DESTRUCTOR) != 0)
            return;

        BRASA_PRECONDITION(ops.destroy != nullptr, "the element type has no destructor");
        ops.destroy(elements, count, ops.context);
    }

    void copy(void* destination, const void* source, std::uint32_t count, const brasa_element_ops_t& ops) noexcept {
        if (count == 0)
            return;

        if ((ops.flags & BRASA_ELEMENT_BITWISE_COPY) != 0) {
            brasa::detail::copy_bytes(destination, source, std::size_t{count} * ops.size);
            return;
        }

        BRASA_PRECONDITION(ops.copy != nullptr, "the element type cannot be copied");
        ops.copy(destination, source, count, ops.context);
    }

    bool make_room(brasa_vector_t& vector, std::uint64_t required, const brasa_element_ops_t& ops) noexcept {
        return required <= vector.capacity || brasa::detail::try_grow_buffer(vector, required, vector.capacity, layout_of(ops));
    }
}

bool brasa_vector_reserve(brasa_vector_t* vector, uint32_t capacity, const brasa_element_ops_t* ops) {
    return capacity <= vector->capacity || brasa::detail::try_reserve_buffer(*vector, capacity, layout_of(*ops));
}

void* brasa_vector_push(brasa_vector_t* vector, const brasa_element_ops_t* ops) {
    return brasa_vector_insert(vector, vector->count, ops);
}

void* brasa_vector_insert(brasa_vector_t* vector, uint32_t index, const brasa_element_ops_t* ops) {
    BRASA_PRECONDITION(index <= vector->count, "vector index out of range");
    if (!make_room(*vector, std::uint64_t{vector->count} + 1, *ops))
        return nullptr;

    std::byte* const element = element_at(*vector, index, *ops);
    // SAFETY: the element type must be trivially relocatable, and the capacity covers the new positions.
    brasa::detail::move_bytes(element + ops->size, element, std::size_t{vector->count - index} * ops->size);
    construct(element, 1, *ops);
    ++vector->count;
    return element;
}

bool brasa_vector_resize(brasa_vector_t* vector, uint32_t count, const brasa_element_ops_t* ops) {
    if (count <= vector->count) {
        destroy(element_at(*vector, count, *ops), vector->count - count, *ops);
        vector->count = count;
        return true;
    }

    if (!make_room(*vector, count, *ops))
        return false;

    construct(element_at(*vector, vector->count, *ops), count - vector->count, *ops);
    vector->count = count;
    return true;
}

bool brasa_vector_copy(brasa_vector_t* destination, const brasa_vector_t* source, const brasa_element_ops_t* ops) {
    if (destination == source)
        return true;

    if (!brasa_vector_reserve(destination, source->count, ops))
        return false;

    brasa_vector_clear(destination, ops);
    copy(destination->data, source->data, source->count, *ops);
    destination->count = source->count;
    return true;
}

void brasa_vector_pop(brasa_vector_t* vector, const brasa_element_ops_t* ops) {
    BRASA_PRECONDITION(vector->count != 0, "vector is empty");
    brasa_vector_erase(vector, vector->count - 1, 1, ops);
}

void brasa_vector_erase(brasa_vector_t* vector, uint32_t index, uint32_t count, const brasa_element_ops_t* ops) {
    BRASA_PRECONDITION(index <= vector->count && count <= vector->count - index, "vector index out of range");
    std::byte* const first = element_at(*vector, index, *ops);
    destroy(first, count, *ops);
    // SAFETY: the element type must be trivially relocatable, and the elements overwritten here were destroyed.
    const std::size_t removed = std::size_t{count} * ops->size;
    brasa::detail::move_bytes(first, first + removed, std::size_t{vector->count - index - count} * ops->size);
    vector->count -= count;
}

void brasa_vector_erase_swap(brasa_vector_t* vector, uint32_t index, const brasa_element_ops_t* ops) {
    BRASA_PRECONDITION(index < vector->count, "vector index out of range");
    std::byte* const element = element_at(*vector, index, *ops);
    const std::byte* const last = element_at(*vector, vector->count - 1, *ops);
    destroy(element, 1, *ops);
    // SAFETY: the element type must be trivially relocatable, and `element` was destroyed.
    if (element != last)
        brasa::detail::copy_bytes(element, last, ops->size);

    --vector->count;
}

void brasa_vector_clear(brasa_vector_t* vector, const brasa_element_ops_t* ops) {
    destroy(vector->data, vector->count, *ops);
    vector->count = 0;
}

void brasa_vector_reset(brasa_vector_t* vector, const brasa_element_ops_t* ops) {
    brasa_vector_clear(vector, ops);
    if (vector->data != nullptr)
        brasa::detail::free_buffer(*vector, layout_of(*ops));
}
