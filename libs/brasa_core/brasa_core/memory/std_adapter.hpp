#pragma once

#include <brasa_core/failure.hpp>
#include <brasa_core/memory/allocator.hpp>

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace brasa::memory {
    /// @brief Lets standard library containers allocate through an `Allocator`.
    ///
    /// Pass it as the allocator of the container, as in `std::vector<int, StdAdapter<int>> values(StdAdapter<int>{&allocator})`.
    /// An adapter created without an allocator uses the default allocator.
    ///
    /// Move assignment and swap also transfer the allocator between containers. Copy assignment keeps the allocator of the destination.
    /// Two adapters are equal if they use the same allocator, even if their element types differ.
    ///
    /// @pre The allocator outlives the adapters and containers that use it.
    /// @note Thread safety: the same as the allocator it uses.
    template<typename T>
    class StdAdapter {
    public:
        using value_type = T;
        using propagate_on_container_copy_assignment = std::false_type;
        using propagate_on_container_move_assignment = std::true_type;
        using propagate_on_container_swap = std::true_type;
        using is_always_equal = std::false_type;

        StdAdapter() noexcept = default;

        /// @param allocator Allocates and frees the memory of the container. If null, the default allocator is used.
        explicit StdAdapter(Allocator* allocator) noexcept
            : m_allocator(allocator) {}

        template<typename U>
        StdAdapter(const StdAdapter<U>& other) noexcept
            : m_allocator(other.allocator()) {}

        /// @brief Allocates uninitialized memory for `count` elements.
        ///
        /// If the allocation fails or the size in bytes overflows, reports `FailureKind::OutOfMemory` through `fail()`.
        /// `fail()` does not return, so `std::bad_alloc` is never thrown.
        ///
        /// @return The memory, to be freed with `deallocate()`, or `nullptr` if `count` is zero.
        [[nodiscard]] T* allocate(std::size_t count) noexcept {
            if (count > SIZE_MAX / sizeof(T))
                fail({.kind = FailureKind::OutOfMemory, .message = "array too large", .size = SIZE_MAX, .alignment = alignof(T)});

            return static_cast<T*>(allocator_or_default(m_allocator).allocate(count * sizeof(T), alignof(T)));
        }

        /// @pre `pointer` is null or came from `allocate()` with the same `count`, on this adapter or on one equal to it.
        void deallocate(T* pointer, std::size_t count) noexcept {
            allocator_or_default(m_allocator).deallocate(pointer, count * sizeof(T), alignof(T));
        }

        /// @brief Returns the allocator passed to the constructor.
        ///
        /// @return `nullptr` if the adapter was created without one.
        [[nodiscard]] Allocator* allocator() const noexcept { return m_allocator; }

        template<typename U>
        [[nodiscard]] bool operator==(const StdAdapter<U>& other) const noexcept {
            return &allocator_or_default(m_allocator) == &allocator_or_default(other.allocator());
        }

    private:
        Allocator* m_allocator = nullptr;
    };
}
