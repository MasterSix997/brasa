#ifndef BRASA_CORE_C_VECTOR_H
#define BRASA_CORE_C_VECTOR_H

/**
 * @file vector.h
 * @brief Creates and changes arrays that grow as needed, for any element type described by a `brasa_element_ops_t`.
 *
 * Every call on a vector must receive the operations of the same element type. `vector` and `ops` cannot be `NULL`.
 * Both belong to the caller, and the functions use these pointers only during the call.
 *
 * Elements are moved by copying their bytes, so an element must not store a pointer into itself.
 * An element belongs to its vector. A pointer to it is valid until the element is moved or removed.
 *
 * The functions that can allocate return `false` or `NULL` on failure and leave the vector unchanged.
 */

#include <brasa_core/c/allocator.h>
#include <brasa_core/export.h>

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// @brief Holds an array of elements that grows as needed.
///
/// A vector whose bytes are all zero is empty and uses the default allocator, as in `brasa_vector_t vector = {0};`.
/// To use another allocator, set `allocator` before the first allocation. It must stay valid until the vector is reset.
///
/// `data` points to `count` elements, in a block with room for `capacity` elements. The vector owns both the elements and the block.
/// Free them with `brasa_vector_reset()`.
///
/// `brasa::Vector<T>` has the same layout. Convert with its `raw()` and `from_raw()`.
///
/// @warning Assigning the struct does not copy the elements, and both structs then point to the same block.
/// To copy the elements, use `brasa_vector_copy()`.
typedef struct brasa_vector_t {
    void* data;
    uint32_t count;
    uint32_t capacity;
    brasa_allocator_t* allocator;
} brasa_vector_t;

/// @brief Flags of `brasa_element_ops_t` that replace a callback with an operation on bytes.
enum {
    /// Elements are constructed by filling them with zeros. `construct` is not called and can be `NULL`.
    BRASA_ELEMENT_ZERO_CONSTRUCT = 1 << 0,
    /// Elements do not need to be destroyed. `destroy` is not called and can be `NULL`.
    BRASA_ELEMENT_NO_DESTRUCTOR = 1 << 1,
    /// Elements are copied by copying their bytes. `copy` is not called and can be `NULL`.
    BRASA_ELEMENT_BITWISE_COPY = 1 << 2
};

/// @brief Describes an element type to the functions of `brasa_vector_t`.
///
/// `size` and `alignment` are in bytes. `alignment` must be a power of two, and `size` a non-zero multiple of it.
/// `flags` combines the `BRASA_ELEMENT_*` values. `context` is passed to every callback and can be `NULL`.
///
/// For a C++ type, `brasa::element_ops()` returns this description.
///
/// @warning The callbacks must not throw. If one does, `std::terminate()` is called.
typedef struct brasa_element_ops_t {
    uint32_t size;
    uint32_t alignment;
    uint32_t flags;
    /// @brief Default-constructs `count` elements in uninitialized memory.
    ///
    /// It is `NULL` if the type has no default constructor.
    void (*construct)(void* elements, uint32_t count, void* context);
    /// @brief Destroys `count` elements without freeing their memory.
    void (*destroy)(void* elements, uint32_t count, void* context);
    /// @brief Copies `count` elements to uninitialized memory.
    ///
    /// It is `NULL` if the type cannot be copied.
    void (*copy)(void* destination, const void* source, uint32_t count, void* context);
    void* context;
} brasa_element_ops_t;

/// @brief Makes room for at least `capacity` elements in total.
///
/// Does nothing if the vector already has that capacity.
///
/// @return `false` if the allocation fails.
/// @note Invalidates: pointers to all elements, if the capacity changes.
BRASA_CORE_API bool brasa_vector_reserve(brasa_vector_t* vector, uint32_t capacity, const brasa_element_ops_t* ops);

/// @brief Adds a default-constructed element at the end.
///
/// @return The new element, which belongs to the vector and stays valid until it is moved or removed, or `NULL` if the allocation fails.
/// @pre The element type has `construct` or `BRASA_ELEMENT_ZERO_CONSTRUCT`.
/// @note Invalidates: pointers to all elements, if the capacity changes.
BRASA_CORE_API void* brasa_vector_push(brasa_vector_t* vector, const brasa_element_ops_t* ops);

/// @brief Inserts a default-constructed element at `index`, keeping the order of the others.
///
/// @return The new element, which belongs to the vector and stays valid until it is moved or removed, or `NULL` if the allocation fails.
/// @pre `index` is at most `count`. The element type has `construct` or `BRASA_ELEMENT_ZERO_CONSTRUCT`.
/// @note Invalidates: pointers to the elements from `index` on, or to all elements if the capacity changes.
BRASA_CORE_API void* brasa_vector_insert(brasa_vector_t* vector, uint32_t index, const brasa_element_ops_t* ops);

/// @brief Changes the number of elements to `count`.
///
/// Destroys elements from the end, or adds default-constructed ones. Never reduces the capacity.
///
/// @return `false` if the allocation fails.
/// @pre To add elements, the element type has `construct` or `BRASA_ELEMENT_ZERO_CONSTRUCT`.
/// @note Invalidates: pointers to the removed elements, or to all elements if the capacity changes.
BRASA_CORE_API bool brasa_vector_resize(brasa_vector_t* vector, uint32_t count, const brasa_element_ops_t* ops);

/// @brief Replaces the elements of `destination` with copies of the elements of `source`.
///
/// `destination` keeps its allocator. If both pointers are the same, the call does nothing.
///
/// @return `false` if the allocation fails. `destination` then keeps its elements.
/// @pre The element type has `copy` or `BRASA_ELEMENT_BITWISE_COPY`. Both vectors hold elements of that type.
/// @note Invalidates: pointers to the elements of `destination`.
BRASA_CORE_API bool brasa_vector_copy(brasa_vector_t* destination, const brasa_vector_t* source, const brasa_element_ops_t* ops);

/// @brief Destroys the last element.
///
/// @pre The vector is not empty.
BRASA_CORE_API void brasa_vector_pop(brasa_vector_t* vector, const brasa_element_ops_t* ops);

/// @brief Removes `count` elements starting at `index`, keeping the order of the others.
///
/// @pre `index + count` is at most the number of elements in the vector.
/// @note Invalidates: pointers to the elements from `index` on.
BRASA_CORE_API void brasa_vector_erase(brasa_vector_t* vector, uint32_t index, uint32_t count, const brasa_element_ops_t* ops);

/// @brief Removes the element at `index` and moves the last element to its place.
///
/// Moves at most one element, unlike `brasa_vector_erase()`, but changes the order.
///
/// @pre `index` is less than `count`.
/// @note Invalidates: pointers to the removed element and to the last one.
BRASA_CORE_API void brasa_vector_erase_swap(brasa_vector_t* vector, uint32_t index, const brasa_element_ops_t* ops);

/// @brief Destroys all elements but keeps the capacity.
BRASA_CORE_API void brasa_vector_clear(brasa_vector_t* vector, const brasa_element_ops_t* ops);

/// @brief Destroys all elements and frees the memory.
///
/// The vector is left empty, keeps its allocator and can be used again.
BRASA_CORE_API void brasa_vector_reset(brasa_vector_t* vector, const brasa_element_ops_t* ops);

#ifdef __cplusplus
}
#endif

#endif
