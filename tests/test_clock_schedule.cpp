#include <doctest.h>

#include "core/clock_schedule.h"

using namespace monilux;

TEST_CASE("times are read leniently and checked") {
    CHECK(parse_time("7") == 420);
    CHECK(parse_time("07:30") == 450);
    CHECK(parse_time("19.05") == 1145);
    CHECK_FALSE(parse_time("24:00"));
    CHECK_FALSE(parse_time("7:5"));
    CHECK_FALSE(parse_time("12:60"));
    CHECK_FALSE(parse_time(""));
    CHECK_FALSE(parse_time("noon"));
}

TEST_CASE("the list stays sorted and without duplicates") {
    CHECK(parse_times("19:30,07:00,bad,19:30") == std::vector<int>{420, 1170});
    CHECK(format_times({420, 1170}) == "07:00,19:30");
}

TEST_CASE("the slot in force and the wait for the next one") {
    const std::vector<int> times{420, 1170};
    const auto noon = clock_state(times, 12 * 3600);
    CHECK(noon->minute == 420);
    CHECK(noon->since_seconds == 5 * 3600);
    CHECK(noon->wait_seconds == 7 * 3600 + 1800);
    const auto night = clock_state(times, 3 * 3600);  // yesterday's last one
    CHECK(night->minute == 1170);
    CHECK(night->since_seconds == 7 * 3600 + 1800);
    CHECK(night->wait_seconds == 4 * 3600);
    CHECK(clock_state(times, 420 * 60)->minute == 420);
    CHECK_FALSE(clock_state({}, 0));
}

TEST_CASE("a single time waits a whole day") {
    const auto state = clock_state({600}, 600 * 60);
    CHECK(state->since_seconds == 0);
    CHECK(state->wait_seconds == 24 * 3600);
}

TEST_CASE("the hour is shown the way Windows shows the time") {
    CHECK(hour_format(L"h:mm tt") == L"h tt");
    CHECK(hour_format(L"tt h:mm") == L"tt h");
    CHECK(hour_format(L"HH:mm") == L"HH");
    CHECK(hour_format(L"H:mm") == L"HH");
    CHECK(hour_format(L"H 'h' mm") == L"HH");
    CHECK(hour_format(L"hh:mm") == L"h tt");  // the halves of the day must be told apart
}
