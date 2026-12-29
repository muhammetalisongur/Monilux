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

TEST_CASE("12 or 24 hours, as the time format says") {
    CHECK(twelve_hours(L"h:mm tt"));
    CHECK(twelve_hours(L"tt hh:mm"));
    CHECK_FALSE(twelve_hours(L"HH:mm"));
    CHECK_FALSE(twelve_hours(L"H 'h' mm"));
}

TEST_CASE("a time is picked column by column") {
    constexpr int kEvening = 18 * 60 + 58;
    CHECK(time_row(kEvening, 0, true) == 6);
    CHECK(time_row(kEvening, 1, true) == 58);
    CHECK(time_row(kEvening, 2, true) == 1);
    CHECK(time_row(kEvening, 0, false) == 18);
    CHECK(with_time_row(kEvening, 0, 0, true) == 12 * 60 + 58);  // 12:58 PM
    CHECK(with_time_row(kEvening, 2, 0, true) == 6 * 60 + 58);
    CHECK(with_time_row(kEvening, 1, 5, true) == 18 * 60 + 5);
    CHECK(with_time_row(30, 2, 1, true) == 12 * 60 + 30);  // 12:30 AM to PM
    for (const bool twelve : {true, false}) {
        for (int minute = 0; minute < 24 * 60; ++minute) {
            for (int column = 0; column < (twelve ? 3 : 2); ++column) {
                const int row = time_row(minute, column, twelve);
                REQUIRE((row >= 0 && row < time_rows(column, twelve)));
                REQUIRE(with_time_row(minute, column, row, twelve) == minute);
            }
        }
    }
}

TEST_CASE("a night left out by day counts until the morning after it") {
    constexpr std::int64_t noon = 1'800'000'000, hour = 3600;
    const NightSkip skip{noon};
    CHECK_FALSE(skip.over(noon, false, false));  // chosen by day it stays
    CHECK(skip.in_force(noon + 8 * hour));       // the evening comes
    CHECK_FALSE(skip.over(noon + 8 * hour, true, false));
    CHECK_FALSE(skip.over(noon + 12 * hour, true, true));
    CHECK(skip.over(noon + 19 * hour, false, true));  // the morning after
    // The computer was off all night: the next evening is not left out as well.
    CHECK(skip.over(noon + 24 * hour, false, false));
    CHECK_FALSE(skip.in_force(noon + 24 * hour));
    CHECK_FALSE(NightSkip{}.over(noon, false, true));
    CHECK_FALSE(NightSkip{}.in_force(noon));
}
