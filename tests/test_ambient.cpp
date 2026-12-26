#include <doctest.h>

#include <limits>
#include <vector>

#include "core/ambient.h"

using namespace monilux;

TEST_CASE("the room's light chooses a level between the two ends") {
    CHECK(light_level(0, 20, 90) == 20);
    CHECK(light_level(1000, 20, 90) == 90);
    CHECK(light_level(50000, 20, 90) == 90);
    CHECK(light_level(-5, 20, 90) == 20);
    CHECK(light_level(std::numeric_limits<double>::quiet_NaN(), 20, 90) == 20);
    int before = 0;
    for (const double lux : std::vector<double>{1, 10, 50, 200, 600}) {
        const int level = light_level(lux, 20, 90);
        CHECK(level > before);
        before = level;
    }
}

TEST_CASE("small changes of the light are not followed") {
    CHECK(light_moved(-1, 50));
    CHECK_FALSE(light_moved(50, 55));
    CHECK(light_moved(50, 60));
    CHECK(light_moved(50, 40));
}
