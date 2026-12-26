#include <doctest.h>

#include "core/shade.h"

using namespace monilux;

TEST_CASE("the scale goes on below 0 % and comes back the same way") {
    Level at = step_level({3, 0}, -5, true);
    CHECK(at.percent == 0);
    CHECK(at.shade == 2);
    at = step_level(at, -5, true);
    CHECK(at.shade == 7);
    at = step_level(at, 10, true);
    CHECK(at.percent == 3);
    CHECK(at.shade == 0);
}

TEST_CASE("both ends hold, and 0 % is the end when there is no shade") {
    CHECK(step_level({0, 98}, -5, true).shade == 100);
    CHECK(step_level({98, 0}, 5, true).percent == 100);
    CHECK(step_level({3, 0}, -5, false).shade == 0);
    CHECK(step_level({0, 40}, -5, false).shade == 0);
    CHECK(step_level({50, 30}, -5, true).percent == 45);  // a left over shade does not count
}

TEST_CASE("the darkest shade still lets the picture through") {
    CHECK(shade_alpha(0) == 0);
    CHECK(shade_alpha(50) == 102);
    CHECK(shade_alpha(100) == 204);
    CHECK(shade_alpha(900) == 204);
}
