#pragma once

#include <brasa_core/failure.hpp>

#include <bit>
#include <cstdint>
#include <utility>

namespace brasa::detail {
    /// Returns the index of the first element for which `before` is false, or `size` if there is none.
    /// @pre All elements for which `before` is true come first.
    template<typename T, typename Before>
    constexpr std::uint32_t partition_point(const T* data, std::uint32_t size, Before before) {
        std::uint32_t first = 0;
        std::uint32_t count = size;
        while (count != 0) {
            const std::uint32_t half = count / 2;
            if (before(data[first + half])) {
                first += half + 1;
                count -= half + 1;
            } else {
                count = half;
            }
        }

        return first;
    }

    // The sort is an introsort: a quicksort that switches to insertion sort for short ranges and to heapsort if the partitions stay uneven.
    // Each range is `size` elements starting at `data`. A partition can leave an empty range on one side of the pivot.

    /// Ranges up to this size use insertion sort.
    inline constexpr std::uint32_t SORT_INSERTION_SIZE = 24;
    /// Ranges above this size choose the pivot from nine elements instead of three.
    inline constexpr std::uint32_t SORT_NINTHER_SIZE = 128;
    /// Total number of positions that `finish_sorted()` can move elements before it gives up.
    inline constexpr std::uint32_t SORT_FINISH_MOVES = 8;

    /// Moves `data[index]` back to its place among the sorted elements before it. Returns the number of positions it moved.
    /// @pre `index` is not zero.
    template<typename T, typename Less>
    constexpr std::uint32_t insert_backward(T* data, std::uint32_t index, Less& less) {
        if (!less(data[index], data[index - 1]))
            return 0;

        T value = std::move(data[index]);
        std::uint32_t hole = index;
        do {
            data[hole] = std::move(data[hole - 1]);
            --hole;
        } while (hole != 0 && less(value, data[hole - 1]));

        data[hole] = std::move(value);
        return index - hole;
    }

    template<typename T, typename Less>
    constexpr void insertion_sort(T* data, std::uint32_t size, Less& less) {
        for (std::uint32_t index = 1; index < size; ++index)
            insert_backward(data, index, less);
    }

    /// Sorts a range that is probably sorted or almost sorted.
    /// Returns false if that needs too many moves, leaving the range partially sorted.
    template<typename T, typename Less>
    constexpr bool finish_sorted(T* data, std::uint32_t size, Less& less) {
        std::uint32_t moves = 0;
        for (std::uint32_t index = 1; index < size; ++index) {
            moves += insert_backward(data, index, less);
            if (moves > SORT_FINISH_MOVES)
                return false;
        }

        return true;
    }

    /// Moves `data[root]` down until neither of its children is greater than it.
    template<typename T, typename Less>
    constexpr void sift_down(T* data, std::uint32_t root, std::uint32_t size, Less& less) {
        T value = std::move(data[root]);
        // `root < size / 2` is true only for nodes with at least one child, and keeps `2 * root + 1` from overflowing.
        while (root < size / 2) {
            std::uint32_t child = 2 * root + 1;
            if (child + 1 < size && less(data[child], data[child + 1]))
                ++child;

            if (!less(value, data[child]))
                break;

            data[root] = std::move(data[child]);
            root = child;
        }

        data[root] = std::move(value);
    }

    /// @pre `size` is not zero.
    template<typename T, typename Less>
    constexpr void heap_sort(T* data, std::uint32_t size, Less& less) {
        for (std::uint32_t root = size / 2; root != 0; --root)
            sift_down(data, root - 1, size, less);

        for (std::uint32_t last = size - 1; last != 0; --last) {
            std::swap(data[0], data[last]);
            sift_down(data, 0, last, less);
        }
    }

    template<typename T, typename Less>
    constexpr void sort_three(T& first, T& second, T& third, Less& less) {
        if (less(second, first))
            std::swap(first, second);

        if (less(third, second)) {
            std::swap(second, third);
            if (less(second, first))
                std::swap(first, second);
        }
    }

    /// Moves the pivot to `data[0]`.
    ///
    /// The rest of the range then has at least one element not greater than the pivot and one not less than it.
    /// They stop the scans of `partition_range()` before the scans leave the range.
    /// @pre `size` is greater than `SORT_INSERTION_SIZE`.
    template<typename T, typename Less>
    constexpr void choose_pivot(T* data, std::uint32_t size, Less& less) {
        const std::uint32_t middle = size / 2;
        sort_three(data[0], data[middle], data[size - 1], less);
        if (size > SORT_NINTHER_SIZE) {
            sort_three(data[1], data[middle - 1], data[size - 2], less);
            sort_three(data[2], data[middle + 1], data[size - 3], less);
            sort_three(data[middle - 1], data[middle], data[middle + 1], less);
        }

        std::swap(data[0], data[middle]);
    }

    struct Partition {
        std::uint32_t pivot;
        bool swapped;
    };

    /// Places the pivot in its final position, with no greater element before it and no smaller element after it.
    ///
    /// Both scans stop at elements equal to the pivot, so a range with many equal elements is still split near the middle.
    /// @pre `choose_pivot()` was called for the range.
    template<typename T, typename Less>
    constexpr Partition partition_range(T* data, std::uint32_t size, Less& less) {
        T pivot = std::move(data[0]);
        std::uint32_t left = 0;
        std::uint32_t right = size;
        bool swapped = false;
        for (;;) {
            do {
                ++left;
                BRASA_PRECONDITION(left < size, "sort order is not strict");
            } while (less(data[left], pivot));

            do {
                --right;
                BRASA_PRECONDITION(right != 0, "sort order is not strict");
            } while (less(pivot, data[right]));

            if (left >= right)
                break;

            std::swap(data[left], data[right]);
            swapped = true;
        }

        data[0] = std::move(data[right]);
        data[right] = std::move(pivot);
        return {right, swapped};
    }

    /// `depth` is the number of partitions allowed before the rest of the range is sorted with `heap_sort()`.
    template<typename T, typename Less>
    constexpr void sort_range(T* data, std::uint32_t size, std::uint32_t depth, Less& less) {
        while (size > SORT_INSERTION_SIZE) {
            if (depth == 0) {
                heap_sort(data, size, less);
                return;
            }

            --depth;
            choose_pivot(data, size, less);
            const Partition partition = partition_range(data, size, less);
            T* const after = data + partition.pivot + 1;
            const std::uint32_t after_size = size - partition.pivot - 1;
            // A partition without swaps suggests that the range was already sorted.
            if (!partition.swapped && finish_sorted(data, partition.pivot, less) && finish_sorted(after, after_size, less))
                return;

            // Recursing only into the smaller part limits the stack to O(log n).
            if (partition.pivot < after_size) {
                sort_range(data, partition.pivot, depth, less);
                data = after;
                size = after_size;
            } else {
                sort_range(after, after_size, depth, less);
                size = partition.pivot;
            }
        }

        insertion_sort(data, size, less);
    }

    template<typename T, typename Less>
    constexpr void sort_elements(T* data, std::uint32_t size, Less& less) {
        if (size > 1)
            sort_range(data, size, 2 * static_cast<std::uint32_t>(std::bit_width(size)), less);
    }
}
