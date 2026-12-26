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

TEST_CASE("a slow change follows the clock and arrives exactly") {
    CHECK(glide_level(80, 30, 1000, 2800, 900) == 80);
    CHECK(glide_level(80, 30, 1000, 2800, 1000) == 80);
    CHECK(glide_level(80, 30, 1000, 2800, 1900) == 55);
    CHECK(glide_level(80, 30, 1000, 2800, 2800) == 30);
    CHECK(glide_level(80, 30, 1000, 2800, 99999) == 30);  // slept over the end
    CHECK(glide_level(-20, 20, 0, 100, 50) == 0);          // out of the extra dimming
    int before = 80;
    for (int now = 1000; now <= 2800; now += 7) {
        const int level = glide_level(80, 30, 1000, 2800, now);
        CHECK((level <= before && level >= before - 1));  // never back, never a jump
        before = level;
    }
}

TEST_CASE("a slow change wakes up once per percent at most") {
    CHECK(glide_wait(80, 30, 1000, 2800, 1000) == 36);
    CHECK(glide_wait(80, 30, 1000, 2800, 2790) == 10);
    CHECK(glide_wait(0, 100, 0, 120, 0) == 5);
    CHECK(glide_wait(50, 50, 0, 1800, 0) == 1800);
    CHECK(glide_wait(80, 30, 1000, 2800, 5000) == 1);
}
