#include <doctest.h>

#include <chrono>
#include <cstdlib>

#include "core/sun.h"

using namespace monilux;
using namespace std::chrono;

namespace {
std::int64_t utc(int y, unsigned m, unsigned d, int hour, int minute) {
    const sys_days day{year{y} / month{m} / std::chrono::day{d}};
    return duration_cast<seconds>(day.time_since_epoch() + hours{hour} + minutes{minute}).count();
}
bool near_time(std::optional<std::int64_t> actual, std::int64_t expected) {
    return actual && std::llabs(*actual - expected) <= 4 * 60;
}
}  // namespace

TEST_CASE("published times: London at the June solstice") {
    const auto noon = utc(2026, 6, 21, 12, 0);
    CHECK(near_time(period_start(Period::sunrise, noon, 51.5074, -0.1278), utc(2026, 6, 21, 3, 43)));
    CHECK(near_time(period_start(Period::solar_noon, noon, 51.5074, -0.1278), utc(2026, 6, 21, 12, 2)));
    CHECK(near_time(period_start(Period::dusk, noon, 51.5074, -0.1278), utc(2026, 6, 21, 21, 9)));
}

TEST_CASE("published times: equator at the March equinox") {
    const auto noon = utc(2026, 3, 20, 12, 0);
    CHECK(near_time(period_start(Period::sunrise, noon, 0, 0), utc(2026, 3, 20, 6, 4)));
    CHECK(near_time(period_start(Period::solar_noon, noon, 0, 0), utc(2026, 3, 20, 12, 7)));
}

TEST_CASE("the period in force and the next change") {
    const auto state = sun_state(utc(2026, 3, 20, 9, 0), 0, 0);
    CHECK(state.period == Period::sunrise);
    CHECK_FALSE(state.dark());
    REQUIRE(state.next.has_value());
    CHECK(near_time(state.next, utc(2026, 3, 20, 12, 7)));
    CHECK(near_time(state.since, utc(2026, 3, 20, 6, 4)));
    CHECK(sun_state(utc(2026, 3, 21, 2, 0), 0, 0).period == Period::night);
}

TEST_CASE("far east longitude: the solar day differs from the UTC date") {
    // Morning in Auckland is the previous evening in UTC.
    CHECK(sun_state(utc(2026, 3, 19, 21, 0), -36.85, 174.76).period == Period::sunrise);
}

TEST_CASE("polar day and polar night keep a sensible period") {
    CHECK_FALSE(sun_state(utc(2026, 6, 21, 12, 30), 80, 0).dark());
    CHECK_FALSE(sun_state(utc(2026, 6, 21, 0, 30), 80, 0).dark());
    CHECK(sun_state(utc(2026, 12, 21, 12, 30), 85, 0).dark());
}

TEST_CASE("positions outside the globe are rejected") {
    CHECK(valid_position(-90, 180));
    CHECK_FALSE(valid_position(91, 0));
    CHECK_FALSE(valid_position(0, 181));
}

TEST_CASE("offsets move the morning and the evening") {
    const auto dusk = *period_start(Period::sunset_start, utc(2026, 3, 20, 12, 0), 0, 0);
    CHECK(sun_state(dusk + 60, 0, 0).period == Period::sunset_start);
    CHECK(sun_state(dusk + 60, 0, 0, {0, 30}).period == Period::solar_noon);
    const auto later = sun_state(dusk + 31 * 60, 0, 0, {0, 30});
    CHECK(later.period == Period::sunset_start);
    CHECK(later.since == dusk + 30 * 60);
}
