#include <gtest/gtest.h>

#include "error_domains.hpp"

#include <charconv>
#include <format>
#include <limits>
#include <source_location>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

using namespace brasa;
using namespace brasa::err::testing;

namespace metadata {
    enum class Asset : std::uint8_t { missing, corrupt };
    enum class Probe : std::uint8_t { miss };
    enum class Wide : std::uint32_t { huge = 4000 };

    struct Point {
        int x;
        int y;
    };
}

template<>
struct brasa::err::domain_traits<metadata::Asset> {
    static constexpr std::string_view name = "Asset";
};

template<>
struct brasa::err::domain_traits<metadata::Probe> {
    static constexpr bool capture_origin_trace = false;
};

template<>
struct brasa::err::domain_traits<metadata::Wide> {
    static std::string_view code_name(metadata::Wide code) { return code == metadata::Wide::huge ? "huge" : ""; }
};

template<>
struct std::formatter<metadata::Point, char> : std::formatter<std::string, char> {
    auto format(const metadata::Point& point, std::format_context& context) const {
        return std::formatter<std::string, char>::format(std::format("({}, {})", point.x, point.y), context);
    }
};

static_assert(sizeof(err::detail::ErrorRecord) == sizeof(brasa_error));
static_assert(std::is_same_v<decltype(err::fail(ParseCode::invalid).with("key", 1)), err::Error<ParseCode>>);
static_assert(!err::FieldValueType<std::vector<int>>);

namespace {
    template<typename T>
    void expect_number(T value) {
        char buffer[64];
        const auto converted = std::to_chars(buffer, buffer + sizeof(buffer), value);

        ASSERT_EQ(converted.ec, std::errc{});
        EXPECT_EQ(err::FieldValue<T>::text(value), std::string(buffer, converted.ptr));
    }

    template<typename T>
    void expect_integer_range() {
        expect_number(std::numeric_limits<T>::lowest());
        expect_number(T{0});
        expect_number(std::numeric_limits<T>::max());
    }

    template<typename T>
    void expect_float_range() {
        expect_number(T{0});
        expect_number(-T{0});
        expect_number(T{1} / T{10});
        expect_number(std::numeric_limits<T>::lowest());
        expect_number(std::numeric_limits<T>::max());
        expect_number(std::numeric_limits<T>::denorm_min());
        expect_number(std::numeric_limits<T>::infinity());
        expect_number(-std::numeric_limits<T>::infinity());
        expect_number(std::numeric_limits<T>::quiet_NaN());
    }

    using Layers = err::Group<metadata::Asset, ParseCode, FileCode>;

    err::Error<Layers> three_layers() {
        auto inner = err::fail(FileCode::missing);
        auto middle = err::fail(ParseCode::invalid, "bad header");
        middle.set_cause(std::move(inner));
        err::Error<Layers> outer(metadata::Asset::corrupt);
        outer.set_cause(std::move(middle));
        return outer;
    }
}

TEST(Metadata, DomainName_DefaultsToUnqualifiedTypeName) {
    EXPECT_EQ(err::domain_info<ParseCode>().name, "ParseCode");
    EXPECT_EQ(err::fail(FileCode::missing).domain_name(), "FileCode");
}

TEST(Metadata, DomainName_UsesTraitsName) {
    EXPECT_EQ(err::fail(metadata::Asset::corrupt).domain_name(), "Asset");
}

TEST(Metadata, DomainInfo_KeepsDomainId) {
    EXPECT_EQ(err::domain_info<FileCode>().id, err::domain_id<FileCode>());
    EXPECT_EQ(err::fail(FileCode::missing).domain(), err::domain_id<FileCode>());
}

TEST(Metadata, CodeName_ReflectsEnumerator) {
    EXPECT_EQ(err::fail(ParseCode::invalid).code_name(), "invalid");
    EXPECT_EQ(err::fail(metadata::Asset::missing).code_name(), "missing");
}

TEST(Metadata, CodeName_EmptyBeyondReflectionRange) {
    EXPECT_TRUE(err::fail(FileCode::missing).code_name().empty());
}

TEST(Metadata, CodeName_UsesTraitsFunction) {
    EXPECT_EQ(err::fail(metadata::Wide::huge).code_name(), "huge");
}

TEST(Metadata, Widening_PreservesNames) {
    err::Error<Layers> widened = err::fail(metadata::Asset::missing);

    EXPECT_EQ(widened.domain_name(), "Asset");
    EXPECT_EQ(widened.code_name(), "missing");
}

TEST(Metadata, View_WalksWholeCauseChain) {
    const auto outer = three_layers();
    const err::ErrorView view = outer.view();

    ASSERT_TRUE(view.has_cause());
    const auto middle = view.cause();
    ASSERT_TRUE(middle.has_value());
    EXPECT_EQ(middle->domain_name(), "ParseCode");
    EXPECT_EQ(middle->message(), "bad header");

    const auto inner = middle->cause();
    ASSERT_TRUE(inner.has_value());
    EXPECT_EQ(inner->domain(), err::domain_id<FileCode>());
    EXPECT_FALSE(inner->has_cause());
    EXPECT_FALSE(inner->cause().has_value());
}

TEST(Metadata, View_IsAndAsMatchOnlyTheirDomain) {
    const auto error = err::fail(ParseCode::invalid);
    const err::ErrorView view = error.view();

    EXPECT_TRUE(view.is<ParseCode>());
    EXPECT_FALSE(view.is<FileCode>());
    EXPECT_EQ(view.as<ParseCode>(), ParseCode::invalid);
    EXPECT_FALSE(view.as<FileCode>().has_value());
}

TEST(Metadata, FormattedFail_FormatsMessageAndRecordsCallSite) {
    const auto line = std::source_location::current().line() + 1;
    const auto error = err::fail(ParseCode::invalid, "line {} column {}", 3, 14);

    EXPECT_EQ(error.message(), "line 3 column 14");
    EXPECT_EQ(error.origin().line, line);
}

TEST(Metadata, FormattedFail_AcceptsLiteralWithoutArguments) {
    EXPECT_EQ(err::fail(ParseCode::invalid, "plain {{text}}").message(), "plain {text}");
}

TEST(Metadata, With_ConvertsSupportedValues) {
    const std::string path = "save.dat";
    const int offset = 4096;
    const auto error = err::fail(ParseCode::invalid)
        .with("path", path)
        .with("literal", "text")
        .with("ratio", 0.5)
        .with("ok", false)
        .with("string", String("owned"))
        .with("view", StringView("viewed"))
        .with("point", metadata::Point{1, 2})
        .with(ERR_FIELD(offset));

    const auto fields = error.fields();
    ASSERT_EQ(fields.size(), 8u);
    EXPECT_EQ(fields[0].value, "save.dat");
    EXPECT_EQ(fields[1].value, "text");
    EXPECT_EQ(fields[2].value, "0.5");
    EXPECT_EQ(fields[3].value, "false");
    EXPECT_EQ(fields[4].value, "owned");
    EXPECT_EQ(fields[5].value, "viewed");
    EXPECT_EQ(fields[6].value, "(1, 2)");
    EXPECT_EQ(fields[7].key, "offset");
    EXPECT_EQ(fields[7].value, "4096");
}

TEST(Metadata, CaptureOptOut_CreatesNoPayload) {
    const auto error = err::fail(metadata::Probe::miss);

    EXPECT_FALSE(error.has_details());
    EXPECT_TRUE(error.raw_frames().empty());
}

TEST(Metadata, Describe_ListsIdentityFieldsOriginAndCauses) {
    auto error = three_layers();
    error.with("asset", "hero.mesh");

    const std::string text = err::describe(error.view()).c_str();

    EXPECT_TRUE(text.starts_with("Asset::corrupt\n  asset: hero.mesh\n  at ")) << text;
    EXPECT_NE(text.find("\n  caused by ParseCode::invalid: bad header\n    at "), std::string::npos) << text;
    EXPECT_NE(text.find("\n    caused by FileCode::#4275878552\n      at "), std::string::npos) << text;
    EXPECT_NE(text.find("metadata_tests.cpp:"), std::string::npos) << text;
}

TEST(Metadata, Formatter_MatchesDescribe) {
    const auto error = err::fail(ParseCode::invalid, "bad header");

    EXPECT_EQ(std::format("{}", error), err::describe(error.view()));
    EXPECT_EQ(std::format("{}", error.view()), err::describe(error.view()));
}

TEST(Metadata, EmptyRecord_HasNullDomainAndDetails) {
    const err::detail::ErrorRecord record;

    EXPECT_EQ(record.data.domain, nullptr);
    EXPECT_EQ(record.data.details, nullptr);
    EXPECT_EQ(record.data.code, 0u);
    EXPECT_EQ(record.data.line, 0u);
    EXPECT_EQ(record.data.file, nullptr);
    EXPECT_EQ(record.data.function, nullptr);
}

TEST(Metadata, OriginConversion_KeepsSourceNamesAndLine) {
    const auto site = std::source_location::current();
    const err::Origin origin = err::Origin::from(site);

    EXPECT_EQ(origin.file, site.file_name());
    EXPECT_EQ(origin.function, site.function_name());
    EXPECT_EQ(origin.line, site.line());
}

TEST(Metadata, FieldValue_KeepsIntegerRepresentations) {
    expect_integer_range<char>();
    expect_integer_range<signed char>();
    expect_integer_range<unsigned char>();

    expect_integer_range<short>();
    expect_integer_range<unsigned short>();

    expect_integer_range<int>();
    expect_integer_range<unsigned>();

    expect_integer_range<long>();
    expect_integer_range<unsigned long>();

    expect_integer_range<long long>();
    expect_integer_range<unsigned long long>();
}

TEST(Metadata, FieldValue_KeepsFloatingPointRepresentations) {
    expect_float_range<float>();
    expect_float_range<double>();
    expect_float_range<long double>();
}
