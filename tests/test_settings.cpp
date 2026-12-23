#include <doctest.h>

#include "core/settings.h"

using monilux::Settings;

TEST_CASE("values are read by section and key") {
    const auto s = Settings::parse("[general]\nlanguage=tr\n[flyout]\nlinked=1\n");
    REQUIRE(s.has_value());
    CHECK(s->get("general", "language") == "tr");
    CHECK(s->get_int("flyout", "linked", 0) == 1);
    CHECK(s->get("general", "missing", "x") == "x");
    CHECK(s->get("missing", "language", "x") == "x");
}

TEST_CASE("BOM, CRLF, comments, blank lines and spaces around names are accepted") {
    const auto s = Settings::parse("\xEF\xBB\xBF; comment\r\n\r\n[general]\r\n language = tr \r\n# other\r\n");
    REQUIRE(s.has_value());
    CHECK(s->get("general", "language") == "tr");
}

TEST_CASE("device paths are valid section names and values may contain '='") {
    const auto s = Settings::parse("[\\\\?\\DISPLAY#ABC#{id}]\nname=a=b\n");
    REQUIRE(s.has_value());
    CHECK(s->get("\\\\?\\DISPLAY#ABC#{id}", "name") == "a=b");
}

TEST_CASE("malformed text is rejected") {
    CHECK_FALSE(Settings::parse("[general]\nno equals sign\n").has_value());
    CHECK_FALSE(Settings::parse("[general\n").has_value());
    CHECK_FALSE(Settings::parse("=value\n").has_value());
}

TEST_CASE("get_int falls back for anything that is not a whole int") {
    const auto s = Settings::parse("[a]\nx=12a\ny=99999999999\nz=\nn=-7\n");
    REQUIRE(s.has_value());
    CHECK(s->get_int("a", "x", 5) == 5);
    CHECK(s->get_int("a", "y", 5) == 5);
    CHECK(s->get_int("a", "z", 5) == 5);
    CHECK(s->get_int("a", "n", 5) == -7);
}

TEST_CASE("serialize and parse keep every value") {
    Settings s;
    s.set("general", "language", "ar");
    s.set("general", "language", "ja");
    s.set("monitor", "level", "40");
    const auto back = Settings::parse(s.serialize());
    REQUIRE(back.has_value());
    CHECK(back->get("general", "language") == "ja");
    CHECK(back->get_int("monitor", "level", 0) == 40);
}

TEST_CASE("a line break in a value cannot inject another key") {
    Settings s;
    s.set("a", "x", "1\n[b]\ny=2");
    const auto back = Settings::parse(s.serialize());
    REQUIRE(back.has_value());
    CHECK(back->get("b", "y", "none") == "none");
}
