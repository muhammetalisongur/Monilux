#include <doctest.h>

#include "core/motion.h"

using monilux::stagger;

TEST_CASE("each row starts after the one before and all of them arrive") {
    CHECK(stagger(0, 0, 45, 360) == 0);
    CHECK(stagger(45, 1, 45, 360) == 0);
    CHECK(stagger(100, 0, 45, 360) > stagger(100, 1, 45, 360));
    CHECK(stagger(360, 0, 45, 360) == 1);
    CHECK(stagger(360 + 10 * 45, 10, 45, 360) == 1);
}
