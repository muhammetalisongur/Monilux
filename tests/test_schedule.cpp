#include <doctest.h>

#include "core/schedule.h"

using namespace monilux;

TEST_CASE("a preset is due once per period") {
    SunState state{Period::dusk, 1000, std::nullopt};
    CHECK(preset_due(state, 0, true, false));
    CHECK_FALSE(preset_due(state, 1000, true, false));
    state.since = 5000;
    CHECK(preset_due(state, 1000, true, false));
}

TEST_CASE("nothing is applied when off or while locked") {
    const SunState state{Period::dusk, 1000, std::nullopt};
    CHECK_FALSE(preset_due(state, 0, false, false));
    CHECK_FALSE(preset_due(state, 0, true, true));
}

TEST_CASE("small differences in the computed start do not repeat a preset") {
    const SunState state{Period::dusk, 1030, std::nullopt};
    CHECK_FALSE(preset_due(state, 1000, true, false));
}
