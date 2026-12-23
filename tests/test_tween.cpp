#include <doctest.h>

#include "core/tween.h"

using monilux::Tween;

TEST_CASE("eases out from the current value to the target") {
    Tween t;
    t.set(0);
    t.aim(100, 1000, 200);
    CHECK(t.at(1000) == doctest::Approx(0));
    CHECK(t.at(1100) > 50);  // fast first, slow at the end
    CHECK(t.at(1100) < 100);
    CHECK(t.at(1200) == doctest::Approx(100));
    CHECK(t.at(5000) == doctest::Approx(100));
    CHECK_FALSE(t.done(1199));
    CHECK(t.done(1200));
}

TEST_CASE("a new target starts where the value is now") {
    Tween t;
    t.set(0);
    t.aim(100, 0, 100);
    const float middle = t.at(50);
    t.aim(0, 50, 100);
    CHECK(t.at(50) == doctest::Approx(middle));
    CHECK(t.target() == doctest::Approx(0));
}

TEST_CASE("duration 0 jumps (animations turned off)") {
    Tween t;
    t.aim(40, 7, 0);
    CHECK(t.at(7) == doctest::Approx(40));
    CHECK(t.done(7));
}

TEST_CASE("aiming at the same target does not restart") {
    Tween t;
    t.set(0);
    t.aim(10, 0, 100);
    t.aim(10, 90, 100);
    CHECK(t.done(100));
}
