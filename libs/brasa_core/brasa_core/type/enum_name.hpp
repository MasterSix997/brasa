#pragma once

#include <brasa_core/string_view.hpp>
#include <brasa_core/type/detail/signature.hpp>

#include <cstdint>
#include <type_traits>
#include <utility>

namespace brasa::detail {
    template<typename E, E... Values>
    constexpr StringView enum_signature() noexcept {
        return BRASA_DETAIL_SIGNATURE;
    }

    // Returns the position where the last argument before `end` starts. Separators inside brackets belong to the argument itself.
    constexpr std::uint32_t argument_start(StringView text, std::uint32_t end) noexcept {
        std::uint32_t depth = 0;
        for (; end > 0; --end) {
            const char character = text[end - 1];
            if (character == '>' || character == ')' || character == '}' || character == ']') {
                ++depth;
            } else if (character == '<' || character == '(' || character == '{' || character == '[') {
                if (depth == 0)
                    break;

                --depth;
            } else if (character == ',' && depth == 0) {
                break;
            }
        }

        return end;
    }

    template<typename E>
    struct EnumRange {
        using Value = std::underlying_type_t<E>;

        static constexpr int LIMIT = 128;
        static constexpr int FIRST = std::is_signed_v<Value> ? -LIMIT : 0;
        static constexpr int LAST = std::is_same_v<Value, bool> ? 1 : std::is_signed_v<Value> && sizeof(Value) == 1 ? LIMIT - 1 : LIMIT;
        static constexpr std::uint32_t COUNT = LAST - FIRST + 1;
    };

    template<typename E, int... Offsets>
    constexpr StringView enum_range_signature(std::integer_sequence<int, Offsets...>) noexcept {
        using Range = EnumRange<E>;
        return enum_signature<E, static_cast<E>(Range::FIRST + Offsets)...>();
    }

    template<std::uint32_t Count>
    struct EnumeratorList {
        StringView names[Count];
        std::uint32_t first = 0;
        std::uint32_t entries = 0;
        std::uint32_t bytes = 0;
        bool complete = false;
    };

    // One signature lists all the values, as in `Color::Red, Color::Green, (Color)2`. Only a value with an enumerator ends with a name.
    // The list is read from the end, because the name or the number is the last part of each value.
    // The text before it, `Color::` or `(Color)` in the example, is the same for all names and for all numbers.
    // Each of the two is measured only once and then skipped, to reduce the compile time.
    template<std::uint32_t Count>
    consteval EnumeratorList<Count> read_enumerators(StringView signature) noexcept {
#if defined(_MSC_VER) && !defined(__clang__)
        constexpr StringView AFTER_LIST = ">(void) noexcept";
        constexpr StringView SEPARATOR = ",";
        constexpr char BEFORE_LIST = ',';
#elif defined(__clang__)
        constexpr StringView AFTER_LIST = ">]";
        constexpr StringView SEPARATOR = ", ";
        constexpr char BEFORE_LIST = '<';
#else
        constexpr StringView AFTER_LIST = "}]";
        constexpr StringView SEPARATOR = ", ";
        constexpr char BEFORE_LIST = '{';
#endif
        EnumeratorList<Count> list;
        const char* const text = signature.data();
        std::uint32_t end = signature.size() - AFTER_LIST.size();
        std::uint32_t last = 0;
        std::uint32_t name_prefix = 0;
        std::uint32_t number_prefix = 0;
        for (std::uint32_t index = Count; index > 0; --index) {
            std::uint32_t start = end;
            while (start > 0 && is_identifier(text[start - 1]))
                --start;

            const bool named = start < end && !is_digit(text[start]);
            if (named) {
                list.names[index - 1] = StringView(text + start, end - start);
                list.first = index - 1;
                list.bytes += end - start + 1;
                if (last == 0)
                    last = index;
            } else if (start > 0 && text[start - 1] == '-') {
                --start;
            }

            std::uint32_t& prefix = named ? name_prefix : number_prefix;
            if (prefix == 0) {
                prefix = start - argument_start(signature, start);
                if (text[start - prefix] == ' ')
                    --prefix;
            }

            if (start <= prefix + SEPARATOR.size())
                return list;

            end = start - prefix;
            if (index == 1)
                break;

            end -= SEPARATOR.size();
            if (text[end] != ',')
                return list;
        }

        list.entries = last != 0 ? last - list.first : 0;
        list.complete = text[end - 1] == BEFORE_LIST;
        return list;
    }

    // Names of the values from the first to the last enumerator, stored one after the other, each with a null terminator.
    // The name of the value `first + i` starts at `offsets[i]`. If the value has no name, `offsets[i + 1]` is the same.
    template<std::uint32_t Entries, std::uint32_t Bytes>
    struct EnumNames {
        std::uint16_t offsets[Entries + 1] = {};
        char text[Bytes + 1] = {};
        int first = 0;
    };

    template<typename E>
    consteval auto make_enum_names() noexcept {
        using Range = EnumRange<E>;
        // Clang does not know the enumerators of an enum declared inside a template until a name is looked up in the enum.
        [[maybe_unused]] constexpr bool LOOKED_UP = requires { E::lookup; };
        constexpr auto LIST = read_enumerators<Range::COUNT>(enum_range_signature<E>(std::make_integer_sequence<int, Range::COUNT>()));
        static_assert(LIST.complete, "the compiler wrote the enumerators in an unknown format");
        static_assert(LIST.bytes <= UINT16_MAX, "the names of the enumerators are too long");
        EnumNames<LIST.entries, LIST.bytes> result;
        result.first = Range::FIRST + static_cast<int>(LIST.first);
        std::uint32_t size = 0;
        for (std::uint32_t entry = 0; entry < LIST.entries; ++entry) {
            const StringView name = LIST.names[LIST.first + entry];
            for (const char character: name)
                result.text[size++] = character;

            if (!name.empty())
                ++size;

            result.offsets[entry + 1] = static_cast<std::uint16_t>(size);
        }

        return result;
    }

    template<typename E>
    inline constexpr auto ENUM_NAMES = make_enum_names<E>();

    template<std::uint32_t Entries, std::uint32_t Bytes>
    constexpr StringView find_enum_name(const EnumNames<Entries, Bytes>& names, std::uint32_t entry) noexcept {
        if (entry >= Entries)
            return {};

        const std::uint32_t start = names.offsets[entry];
        const std::uint32_t end = names.offsets[entry + 1];
        return end != start ? StringView(names.text + start, end - start - 1) : StringView();
    }
}

namespace brasa {
    /// @brief Accepts enums with a fixed underlying type: any `enum class`, or an `enum` that declares the type, as in `enum Color : int`.
    ///
    /// `enum_name()` needs a fixed type because it converts each number in its range to the enum to find out which ones have a name.
    /// Without a fixed type, some of those numbers can be outside the values of the enum, and converting them is undefined behavior.
    template<typename E>
    concept FixedEnum = std::is_enum_v<E> && requires { E{std::underlying_type_t<E>{}}; };

    /// @brief Returns the name of the enumerator that has the given value, without the name of the enum.
    ///
    /// Only values from -128 to 128 are supported. An enumerator outside this range is treated as if it had no name.
    /// If several enumerators have the same value, the name is that of the first one declared.
    ///
    /// @return A null-terminated text with static storage duration.
    /// If the value has no enumerator or is outside the range, the view is empty and its `data()` is null.
    template<FixedEnum E>
    [[nodiscard]] constexpr StringView enum_name(E value) noexcept {
        using Value = std::underlying_type_t<E>;
        constexpr int FIRST = detail::ENUM_NAMES<E>.first;
        const auto number = static_cast<Value>(value);
        if (number < static_cast<Value>(FIRST) || number > static_cast<Value>(detail::EnumRange<E>::LAST))
            return {};

        return detail::find_enum_name(detail::ENUM_NAMES<E>, static_cast<std::uint32_t>(static_cast<int>(number) - FIRST));
    }
}
