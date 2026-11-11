#pragma once

#include <brasa_error/brasa_error.hpp>

#include <cstdint>
#include <string_view>

namespace brasa::err::testing {
    enum class FileCode : std::uint32_t { missing = 0xfedcba98u };
    enum class ParseCode : std::uint16_t { invalid = 7 };

    using Errors = Group<FileCode, Group<ParseCode, FileCode>>;
    using FileResult = Result<int, FileCode>;
    using AppResult = Result<int, Errors>;
}

template<>
struct brasa::err::domain_traits<brasa::err::testing::FileCode> {
    static constexpr std::string_view stable_key = "brasa.test.file";
};
