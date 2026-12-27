#include <doctest.h>

#include "core/tray_style.h"

using namespace monilux;

TEST_CASE("tray style names survive a round trip and unknown names fall back") {
    for (const auto style : {TrayStyle::monilux, TrayStyle::sun, TrayStyle::monitor}) {
        CHECK(parse_tray_style(to_string(style)) == style);
    }
    CHECK(parse_tray_style("") == TrayStyle::monilux);
    CHECK(parse_tray_style("other") == TrayStyle::monilux);
}

TEST_CASE("the knob moves one step per frame and stops on the target") {
    CHECK(approach(2, 5) == 3);
    CHECK(approach(5, 2) == 4);
    CHECK(approach(5, 5) == 5);
}

TEST_CASE("the pulse ends at full size") {
    CHECK(pulse_scale(0) < 100);
    CHECK(pulse_scale(kPulseFrames - 1) == 100);
    CHECK(pulse_scale(99) == 100);
}

TEST_CASE("the sun turns one ray and ends where it started") {
    CHECK(spin_angle(0) > 0);
    for (int f = 1; f < kSpinFrames - 1; ++f) CHECK(spin_angle(f) > spin_angle(f - 1));
    CHECK(spin_angle(kSpinFrames - 2) < 45);
    CHECK(spin_angle(kSpinFrames - 1) == 0);
}

TEST_CASE("the sun glyph follows the level") {
    CHECK_FALSE(bright_sun(0));
    CHECK_FALSE(bright_sun(49));
    CHECK(bright_sun(50));
    CHECK(bright_sun(-1));
}

TEST_CASE("the icon moves unless told not to, also by the earlier setting") {
    Settings settings;
    CHECK(tray_moves(settings));
    settings.set("tray", "knob", "0");
    CHECK_FALSE(tray_moves(settings));
    settings.set("tray", "moves", "1");
    CHECK(tray_moves(settings));
}

TEST_CASE("the sun with the rays: only the rays change with the level") {
    CHECK(parse_tray_style(to_string(TrayStyle::rays)) == TrayStyle::rays);
    for (const int step : {0, 5, 10}) {
        CHECK(outside_sun(0, 0, step) < 0);
        CHECK(outside_sun(0.2f, 0, step) < 0);
        CHECK(outside_sun(0.26f, 0, step) > 0);      // the gap between disc and rays
        CHECK(outside_sun(0.34f, 0, step) < 0);      // where every ray begins
        CHECK(outside_sun(0, -0.34f, step) < 0);     // all around
        CHECK(outside_sun(-0.24f, 0.24f, step) < 0);
        CHECK(outside_sun(0.499f, 0, step) > 0);     // never cut by the edge
    }
    CHECK(outside_sun(0.45f, 0, 10) < 0);
    CHECK(outside_sun(0.45f, 0, 0) > 0);
}
