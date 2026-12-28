#include <doctest.h>

#include "core/monitor_prefs.h"

using namespace monilux;

TEST_CASE("the full range changes nothing") {
    const LevelRange full;
    for (int p : {0, 1, 50, 99, 100}) {
        CHECK(to_hardware(p, full) == p);
        CHECK(from_hardware(p, full) == p);
    }
}

TEST_CASE("a narrowed range maps both ways") {
    const auto range = make_range(20, 70);
    CHECK(to_hardware(0, range) == 20);
    CHECK(to_hardware(50, range) == 45);
    CHECK(to_hardware(100, range) == 70);
    CHECK(from_hardware(45, range) == 50);
    CHECK(from_hardware(5, range) == 0);
    CHECK(from_hardware(90, range) == 100);
}

TEST_CASE("a range is always usable") {
    CHECK(make_range(80, 20).low == 80);
    CHECK(make_range(80, 20).high == 90);
    CHECK(make_range(100, 100).low == 90);
    CHECK(make_range(-5, 300).high == 100);
}

TEST_CASE("inputs have readable names") {
    CHECK(input_name(0x11) == L"HDMI 1");
    CHECK(input_name(0x0F) == L"DisplayPort 1");
    CHECK(input_name(0x13) == L"USB-C");
    CHECK(input_name(0x5A) == L"0x5A");
}

TEST_CASE("an input is numbered only where there are two of its kind") {
    CHECK(input_name(0x11, {0x11, 0x31, 0x41}) == L"HDMI");
    CHECK(input_name(0x11, {0x0F, 0x11, 0x12}) == L"HDMI 1");
    CHECK(input_name(0x12, {0x0F, 0x11, 0x12}) == L"HDMI 2");
    CHECK(input_name(0x0F, {0x0F, 0x11, 0x12}) == L"DisplayPort");
    CHECK(input_name(0x13, {0x13}) == L"USB-C");
}

TEST_CASE("only inputs with a name are offered at a glance, and only as a choice") {
    CHECK(named_inputs({0x11, 0x31, 0x0F}) == std::vector<std::uint8_t>{0x11, 0x0F});
    CHECK(named_inputs({0x11, 0x31, 0x41}).empty());
    CHECK(named_inputs({}).empty());
    CHECK(named_inputs({0x11, 0x31, 0x41}, {0x31}) == std::vector<std::uint8_t>{0x11, 0x31});
}

TEST_CASE("the model is read from the display id") {
    CHECK(monitor_model("\\\\?\\DISPLAY#ABC1234#5&1&0&UID1#{guid}") == "ABC1234");
    CHECK(monitor_model("other") == "other");
}

TEST_CASE("a matched monitor meets the others at one point and keeps its ends") {
    const auto range = with_match(make_range(0, 100), 40, 25);
    CHECK(to_hardware(0, range) == 0);
    CHECK(to_hardware(20, range) == 13);
    CHECK(to_hardware(40, range) == 25);
    CHECK(to_hardware(70, range) == 63);
    CHECK(to_hardware(100, range) == 100);
    CHECK(from_hardware(25, range) == 40);
    CHECK(from_hardware(0, range) == 0);
    CHECK(from_hardware(100, range) == 100);
    int before = -1;
    for (int p = 0; p <= 100; ++p) {
        const int level = to_hardware(p, range);
        CHECK(level >= before);  // more is never darker
        CHECK(to_hardware(from_hardware(level, range), range) == level);
        before = level;
    }
}

TEST_CASE("a match outside the range is left out") {
    CHECK(with_match(make_range(20, 70), 50, 20).at == 0);
    CHECK(with_match(make_range(20, 70), 50, 80).at == 0);
    CHECK(with_match(make_range(20, 70), 0, 40).at == 0);
    CHECK(with_match(make_range(20, 70), 100, 40).at == 0);
    CHECK(with_match(make_range(20, 70), 50, 40).at == 50);
}
