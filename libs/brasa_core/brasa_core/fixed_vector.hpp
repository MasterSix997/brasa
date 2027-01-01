#pragma once

#include <brasa_core/container/detail/vector_base.hpp>
#include <brasa_core/container/detail/vector_buffer.hpp>
#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/memory/detail/bytes.hpp>
#include <brasa_core/type/relocatable.hpp>

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace brasa {
    namespace detail {
        /// Stores the number of elements.
        ///
        /// The bytes between it and the elements are a member, because the compiler does not keep padding at zero.
        template<std::size_t Size>
        struct FixedVectorHeader {
            std::uint32_t count = 0;
            std::byte unused[Size - sizeof(std::uint32_t)] = {};
        };

        template<>
        struct FixedVectorHeader<sizeof(std::uint32_t)> {
            std::uint32_t count = 0;
        };
    }

    /// @brief Holds a sequence of up to `N` elements inside the object, without allocating memory.
    ///
    /// Has the functions of `Vector`, except `raw()`, `from_raw()` and the ones that manage memory, such as `reserve()` and `reset()`.
    /// A default-constructed `FixedVector` is empty, and so is one whose bytes are all zero.
    ///
    /// Adding an element to a full `FixedVector` reports `FailureKind::Precondition` through `fail()`, which does not return.
    /// This is checked in every build, including when `NDEBUG` is defined. `try_push_back()` returns `false` instead.
    /// If a constructor of `T` throws while elements are added, the vector keeps the elements it had and the exception propagates.
    ///
    /// The bytes after the last element are always zero.
    /// If `T` has no padding, comparing the bytes of two `FixedVector` objects therefore compares their values.
    ///
    /// If `T` has a copy constructor, `FixedVector` has one too. Otherwise, use `copy()`.
    /// If `T` is trivially copyable, so is `FixedVector`, and moving it only copies the elements and leaves the source unchanged.
    /// For other types, moving leaves the source empty. In both cases, the moved elements have new addresses.
    ///
    /// The vector moves its elements by copying their bytes, without running move constructors or destructors.
    /// `T` must therefore be trivially relocatable, as declared by `is_trivially_relocatable`.
    template<typename T, std::uint32_t N>
    class FixedVector : public detail::VectorBase<FixedVector<T, N>, T> {
        static_assert(N > 0, "a fixed vector needs a capacity");
        static_assert(is_trivially_relocatable_v<T>, "the elements of a vector must be trivially relocatable");

        static constexpr bool TRIVIAL = std::is_trivially_copyable_v<T> && std::is_copy_constructible_v<T>;
        static constexpr std::size_t ALIGNMENT = alignof(T) > alignof(std::uint32_t) ? alignof(T) : alignof(std::uint32_t);
        // Rounded up to the alignment, so that the object has no padding at the end.
        static constexpr std::size_t ELEMENT_BYTES = (std::size_t{N} * sizeof(T) + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT;

    public:
        FixedVector() noexcept = default;

        FixedVector(const FixedVector&)
            requires TRIVIAL
        = default;

        FixedVector(const FixedVector& other)
            requires(!TRIVIAL && std::is_copy_constructible_v<T>)
            : detail::VectorBase<FixedVector, T>() {
            this->append(other.span());
        }

        FixedVector(FixedVector&&)
            requires TRIVIAL
        = default;

        FixedVector(FixedVector&& other) noexcept
            requires(!TRIVIAL)
            : detail::VectorBase<FixedVector, T>() {
            take_elements(other);
        }

        FixedVector& operator=(const FixedVector&)
            requires TRIVIAL
        = default;

        FixedVector& operator=(const FixedVector& other)
            requires(!TRIVIAL && std::is_copy_constructible_v<T>)
        {
            if (this != &other)
                *this = FixedVector(other);

            return *this;
        }

        FixedVector& operator=(FixedVector&&)
            requires TRIVIAL
        = default;

        FixedVector& operator=(FixedVector&& other) noexcept
            requires(!TRIVIAL)
        {
            if (this != &other) {
                this->clear();
                take_elements(other);
            }

            return *this;
        }

        ~FixedVector()
            requires std::is_trivially_destructible_v<T>
        = default;

        ~FixedVector()
            requires(!std::is_trivially_destructible_v<T>)
        {
            detail::destroy_elements(data(), size());
        }

        /// @brief Returns a copy of the vector.
        ///
        /// Each element is copied with its copy constructor or, if it has none, with its own `copy()`.
        /// This also copies vectors that have no copy constructor, such as a `FixedVector` of `Vector` elements.
        [[nodiscard]] FixedVector copy() const
            requires CopyableElement<T>
        {
            FixedVector result;
            result.append(this->span());
            return result;
        }

        // SAFETY: `m_elements` has the size and alignment of `N` elements.
        [[nodiscard]] T* data() noexcept { return reinterpret_cast<T*>(m_elements); }

        [[nodiscard]] const T* data() const noexcept { return reinterpret_cast<const T*>(m_elements); }

        [[nodiscard]] std::uint32_t size() const noexcept { return m_header.count; }

        [[nodiscard]] static constexpr std::uint32_t capacity() noexcept { return N; }

    private:
        friend detail::VectorBase<FixedVector, T>;

        void set_size(std::uint32_t count) noexcept { m_header.count = count; }

        // Checked in every build, because writing past the storage would corrupt other objects.
        static void grow(std::uint64_t) noexcept { detail::fail_full_vector(); }

        [[nodiscard]] static bool try_grow(std::uint64_t) noexcept { return false; }

        static void vacate(T* first, std::uint32_t count) noexcept { detail::zero_bytes(first, std::size_t{count} * sizeof(T)); }

        void take_elements(FixedVector& other) noexcept {
            // SAFETY: the elements are trivially relocatable, and `other` forgets them.
            detail::copy_bytes(m_elements, other.m_elements, sizeof(m_elements));
            m_header.count = other.m_header.count;
            other.m_header.count = 0;
            detail::zero_bytes(other.m_elements, sizeof(other.m_elements));
        }

        alignas(ALIGNMENT) detail::FixedVectorHeader<ALIGNMENT> m_header;
        alignas(ALIGNMENT) std::byte m_elements[ELEMENT_BYTES] = {};
    };

    template<typename T, std::uint32_t N>
    struct is_trivially_relocatable<FixedVector<T, N>> : std::true_type {};

    template<typename T, std::uint32_t N>
    struct is_zero_constructible<FixedVector<T, N>> : std::true_type {};
}
