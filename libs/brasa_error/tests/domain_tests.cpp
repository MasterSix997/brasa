#include "error_domains.hpp"

#include <cstdint>
#include <type_traits>
#include <utility>

using namespace brasa;
using namespace brasa::err::testing;

namespace {
    enum class SignedCode : int { invalid = 1 };
    enum class WideCode : std::uint64_t { invalid = 1 };
    enum UnscopedCode : unsigned { invalid = 1 };

    namespace left {
        enum class SameName : unsigned { invalid = 1 };
    }

    namespace right {
        enum class SameName : unsigned { invalid = 1 };
    }

    template<typename T>
    concept CanNameResult = requires { typename err::Result<T, FileCode>; };
}

static_assert(err::ErrorDomain<FileCode>);
static_assert(err::ErrorDomain<ParseCode>);
static_assert(!err::ErrorDomain<SignedCode>);
static_assert(!err::ErrorDomain<WideCode>);
static_assert(!err::ErrorDomain<UnscopedCode>);

static_assert(err::domain_id<FileCode>() == core::hash::fnv1a_64("brasa.test.file"));
static_assert(err::domain_id<FileCode>() != err::domain_id<ParseCode>());
static_assert(err::domain_id<left::SameName>() != err::domain_id<right::SameName>());

static_assert(err::WidensTo<FileCode, Errors>);
static_assert(err::WidensTo<ParseCode, Errors>);
static_assert(!err::WidensTo<Errors, FileCode>);
static_assert(sizeof(Errors) == 1);

static_assert(std::is_same_v<err::Status<FileCode>, err::Result<void, FileCode>>);
static_assert(!CanNameResult<int&>);
static_assert(!std::is_copy_constructible_v<err::Error<FileCode>>);
static_assert(std::is_nothrow_move_constructible_v<err::Error<FileCode>>);
static_assert(!std::is_copy_constructible_v<FileResult>);
static_assert(std::is_nothrow_move_constructible_v<FileResult>);
static_assert(std::is_constructible_v<AppResult, FileResult&&>);
static_assert(!std::is_constructible_v<FileResult, AppResult&&>);
static_assert(std::is_same_v<decltype(std::declval<FileResult&>().value()), int&>);
static_assert(std::is_same_v<decltype(std::declval<const FileResult&>().value()), const int&>);
static_assert(std::is_same_v<decltype(std::declval<FileResult&&>().value()), int&&>);

static_assert(std::is_convertible_v<int, FileResult>);
static_assert(!std::is_constructible_v<FileResult, FileCode>);
static_assert(!std::is_constructible_v<err::Result<unsigned, FileCode>, FileCode>);
static_assert(std::is_constructible_v<FileResult, err::Error<FileCode>&&>);
