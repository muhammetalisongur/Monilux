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
