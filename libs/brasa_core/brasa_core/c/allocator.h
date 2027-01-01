#ifndef BRASA_CORE_C_ALLOCATOR_H
#define BRASA_CORE_C_ALLOCATOR_H

/**
 * @file allocator.h
 * @brief Allocates memory through a replaceable set of callbacks.
 *
 * Every block belongs to the caller, who must resize and free it with the same allocator and alignment used to allocate it.
 * The allocator must stay valid until all of its blocks are freed.
 * Alignments are in bytes and must be a power of two, even when the size is zero.
 */

#include <brasa_core/export.h>

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/// @brief Defines an allocator through three callbacks.
///
/// `context` is passed to every callback and can hold the allocator's state. It can be `NULL`.
///
/// Allocate through `brasa_allocate()`, `brasa_reallocate()` and `brasa_deallocate()` rather than calling the callbacks directly.
/// Those functions handle zero sizes and `NULL` blocks, so the callbacks never receive them.
/// They also report allocation failures, so a callback only has to return `NULL`.
///
/// @note Thread safety: depends on the callbacks.
/// @warning The callbacks must not throw.
typedef struct brasa_allocator_t {
    void* context;

    /// @brief Allocates `size` bytes aligned to `alignment`.
    ///
    /// @return The block, or `NULL` on failure.
    void* (*allocate)(void* context, size_t size, size_t alignment);

    /// @brief Resizes a block, keeping its first `min(old_size, new_size)` bytes.
    ///
    /// The block may move.
    ///
    /// @return The resized block, or `NULL` on failure. The original block is then unchanged.
    void* (*reallocate)(void* context, void* pointer, size_t old_size, size_t new_size, size_t alignment);

    /// @brief Frees a block.
    ///
    /// `size` is the current size of the block, and `alignment` is the one used to allocate it.
    void (*deallocate)(void* context, void* pointer, size_t size, size_t alignment);
} brasa_allocator_t;

/// @brief Returns the default allocator, which uses the system heap.
///
/// @return A pointer owned by the library and valid for as long as the library is loaded.
/// @note Thread safety: can be used from several threads at the same time.
BRASA_CORE_API const brasa_allocator_t* brasa_default_allocator(void);

/// @brief Allocates `size` uninitialized bytes.
///
/// If the allocation fails, reports it through `brasa::fail()`, which does not return.
///
/// @param allocator Allocates the block. If `NULL`, the default allocator is used.
/// @param size Size of the block, in bytes.
/// @param alignment Alignment of the block, in bytes.
/// @return A block that belongs to the caller and stays valid until it is freed or resized, or `NULL` if `size` is zero.
BRASA_CORE_API void* brasa_allocate(const brasa_allocator_t* allocator, size_t size, size_t alignment);

/// @brief Resizes a block, keeping its first `min(old_size, new_size)` bytes.
///
/// The block may move. If the allocation fails, reports it through `brasa::fail()`, which does not return.
///
/// @param allocator Resizes the block. If `NULL`, the default allocator is used.
/// @param pointer The block to resize. If `NULL`, a new block is allocated.
/// @param old_size Current size of the block, in bytes. Ignored if `pointer` is `NULL`.
/// @param new_size New size of the block, in bytes. If zero, the block is freed.
/// @param alignment Alignment of the block, in bytes. Resizing cannot change it.
/// @return A block that belongs to the caller and stays valid until it is freed or resized, or `NULL` if `new_size` is zero.
/// @pre `pointer` is `NULL` or a block from the same allocator.
/// @note Invalidates: every pointer into the original block, even if the block does not move.
BRASA_CORE_API void* brasa_reallocate(
    const brasa_allocator_t* allocator,
    void* pointer,
    size_t old_size,
    size_t new_size,
    size_t alignment
);

/// @brief Frees a block.
///
/// @param allocator Frees the block. If `NULL`, the default allocator is used.
/// @param pointer The block to free. If `NULL`, the call does nothing.
/// @param size Current size of the block, in bytes.
/// @param alignment Alignment used to allocate the block, in bytes.
/// @pre `pointer` is `NULL` or a block from the same allocator.
/// @note Invalidates: every pointer into the block.
BRASA_CORE_API void brasa_deallocate(const brasa_allocator_t* allocator, void* pointer, size_t size, size_t alignment);

#ifdef __cplusplus
}
#endif

#endif
