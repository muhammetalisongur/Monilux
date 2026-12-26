#include <doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>

#include "core/features.h"
#include "core/i18n.h"

using namespace monilux;

namespace {
std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
std::multiset<std::string> placeholders(const std::string& value) {
    static const std::regex pattern("\\{\\d\\}");
    std::multiset<std::string> found;
    for (std::sregex_iterator i(value.begin(), value.end(), pattern), end; i != end; ++i) found.insert(i->str());
    return found;
}
}  // namespace

TEST_CASE("lookup falls back to English and then to the key") {
    Catalog catalog;
    REQUIRE(catalog.load("a=one\nb=two\n", "a=bir\n"));
    CHECK(catalog.get("a") == "bir");
    CHECK(catalog.get("b") == "two");
    CHECK(catalog.get("c") == "c");
}

TEST_CASE("Windows language tags map to the available files") {
    const std::vector<std::string> available{"ar", "en", "es", "pt-BR", "tr", "zh-Hans"};
    CHECK(match_language("tr-TR", available) == "tr");
    CHECK(match_language("es-MX", available) == "es");
    CHECK(match_language("pt-PT", available) == "pt-BR");
    CHECK(match_language("zh-CN", available) == "zh-Hans");
    CHECK(match_language("zh-TW", available) == "en");  // traditional script has no file
    CHECK(match_language("ko-KR", available) == "en");
}

TEST_CASE("every feature has its words") {
    const auto english = parse_catalog(read(std::filesystem::path(MONILUX_LANG_DIR) / "en.ini"));
    REQUIRE(english.has_value());
    for (const FeatureInfo& info : all_features()) {
        CAPTURE(info.label);
        CHECK(english->contains(info.label));
        if (info.group == FeatureGroup::application) CHECK(english->contains(std::string("about_") + info.key));
    }
}

TEST_CASE("every language file has the keys and placeholders of English") {
    const std::filesystem::path folder = MONILUX_LANG_DIR;
    const auto english = parse_catalog(read(folder / "en.ini"));
    REQUIRE(english.has_value());
    int files = 0;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        const std::string name = entry.path().filename().string();
        CAPTURE(name);
        const auto other = parse_catalog(read(entry.path()));
        REQUIRE(other.has_value());
        ++files;
        for (const auto& [key, value] : *english) {
            CAPTURE(key);
            REQUIRE(other->contains(key));
            CHECK_FALSE(other->at(key).empty());
            CHECK(placeholders(other->at(key)) == placeholders(value));
        }
        CHECK(other->size() == english->size());
    }
    CHECK(files == 11);
}
