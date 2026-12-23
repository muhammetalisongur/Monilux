#include <doctest.h>

#include "core/schedule.h"

using namespace monilux;

TEST_CASE("a preset is due once per period") {
    CHECK(preset_due(1000, 0, false));
    CHECK_FALSE(preset_due(1000, 1000, false));
    CHECK(preset_due(5000, 1000, false));
}

TEST_CASE("nothing is applied while locked") { CHECK_FALSE(preset_due(1000, 0, true)); }

TEST_CASE("a computed start that wobbles by seconds does not repeat a preset") {
    CHECK_FALSE(preset_due(1020, 1000, false));
}
