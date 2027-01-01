#pragma once

#include <brasa_core/string_view.hpp>
#include <brasa_core/type/detail/signature.hpp>

#include <cstdint>
#include <type_traits>

namespace brasa::detail {
    template<typename T>
    constexpr StringView type_signature() noexcept {
        return BRASA_DETAIL_SIGNATURE;
    }

    constexpr StringView trailing_identifier(StringView text) noexcept {
        std::uint32_t start = text.size();
        while (start > 0 && is_identifier(text[start - 1]))
            --start;

        if (start == text.size() || is_digit(text[start]))
            return {};

        return text.substr(start);
    }

    constexpr StringView without_template_arguments(StringView name) noexcept {
        if (!name.ends_with(">"))
            return name;

        std::uint32_t depth = 0;
        for (std::uint32_t end = name.size(); end > 0; --end) {
            if (name[end - 1] == '>')
                ++depth;
            else if (name[end - 1] == '<' && --depth == 0)
                return name.substr(0, end - 1);
        }

        return {};
    }

    constexpr StringView type_argument(StringView signature) noexcept {
        // The text before and after the type is the same in every signature, so the signature of `double` gives the size of both.
        constexpr StringView KNOWN = type_signature<double>();
        constexpr std::uint32_t PREFIX = KNOWN.find("double");
        constexpr std::uint32_t SUFFIX = KNOWN.size() - PREFIX - StringView("double").size();
        StringView name = signature.substr(PREFIX, signature.size() - PREFIX - SUFFIX);
        // MSVC adds a space after a template argument that ends with `>`.
        while (name.ends_with(" "))
            name = name.substr(0, name.size() - 1);

        return name;
    }

    // MSVC writes `struct`, `class`, `union` or `enum` before the name of a type, and the other compilers do not.
    // Returns the size of the keyword to remove at `position`, or zero if there is none.
    constexpr std::uint32_t type_keyword_size([[maybe_unused]] StringView text, [[maybe_unused]] std::uint32_t position) noexcept {
#if defined(_MSC_VER) && !defined(__clang__)
        if (position > 0 && is_identifier(text[position - 1]))
            return 0;

        constexpr StringView KEYWORDS[] = {"struct ", "class ", "union ", "enum "};
        for (const StringView keyword: KEYWORDS) {
            if (text.substr(position).starts_with(keyword))
                return keyword.size();
        }
#endif
        return 0;
    }

    constexpr std::uint32_t clean_type_name_size(StringView name) noexcept {
        std::uint32_t size = 0;
        for (std::uint32_t position = 0; position < name.size(); ++position, ++size)
            position += type_keyword_size(name, position);

        return size;
    }

    template<std::uint32_t Size>
    struct StaticText {
        char text[Size + 1] = {};

        [[nodiscard]] constexpr StringView view() const noexcept { return StringView(text, Size); }
    };

    template<typename T>
    consteval auto make_type_name() noexcept {
        constexpr StringView FULL_NAME = type_argument(type_signature<T>());
        StaticText<clean_type_name_size(FULL_NAME)> result;
        std::uint32_t size = 0;
        for (std::uint32_t position = 0; position < FULL_NAME.size(); ++position, ++size) {
            position += type_keyword_size(FULL_NAME, position);
            result.text[size] = FULL_NAME[position];
        }

        return result;
    }

    template<typename T>
    inline constexpr auto TYPE_NAME = make_type_name<T>();
}

namespace brasa {
    /// @brief Returns the full name of `T` as the compiler writes it, with namespaces and template arguments.
    ///
    /// References and top-level `const` and `volatile` are ignored, so `const Position&` has the same name as `Position`.
    /// The name is the same in every translation unit and module built with the same compiler.
    ///
    /// The text is null-terminated and has static storage duration.
    ///
    /// @warning The name can differ between compilers. Do not save it to a file or send it to another program.
    /// @warning Different types can have the same name.
    /// This can happen with types in the anonymous namespaces of different files, or with local types of different functions.
    template<typename T>
    [[nodiscard]] consteval StringView type_name() noexcept {
        return detail::TYPE_NAME<std::remove_cvref_t<T>>.view();
    }

    /// @brief Returns the name of `T` without namespaces, enclosing types or template arguments.
    ///
    /// For example, the short name of `game::Pool<int>` is `Pool`, and the short name of `game::Pool<int>::Slot` is `Slot`.
    /// Types from different namespaces can therefore have the same short name.
    ///
    /// References and top-level `const` and `volatile` are ignored. The text has static storage duration.
    ///
    /// @warning The text is not null-terminated if `T` is a template specialization, such as `game::Pool<int>`.
    /// Do not pass `data()` to a function that expects a C string.
    template<typename T>
        requires(!std::is_array_v<std::remove_cvref_t<T>> && !std::is_pointer_v<std::remove_cvref_t<T>>)
    [[nodiscard]] consteval StringView short_type_name() noexcept {
        constexpr StringView FULL_NAME = type_name<T>();
        // The name of an arithmetic type can have several words, as in `unsigned int`.
        if constexpr (std::is_arithmetic_v<std::remove_cvref_t<T>>) {
            return FULL_NAME;
        } else {
            constexpr StringView SHORT_NAME = detail::trailing_identifier(detail::without_template_arguments(FULL_NAME));
            static_assert(!SHORT_NAME.empty(), "the type has no name");
            return SHORT_NAME;
        }
    }
}
