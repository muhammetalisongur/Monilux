#include <doctest.h>

#include "core/schedule_list.h"

using namespace monilux;

namespace {
constexpr std::int64_t kNoon = 1'750'000'000 - 1'750'000'000 % 86400 + 12 * 3600;  // 12:00 UTC of one day
constexpr SchedulePlace kEquator{0.0, 0.0, {}};
}

TEST_CASE("entries are added, changed and removed") {
    Settings settings;
    const int first = add_entry(settings, 7 * 60, 40);
    const int second = add_entry(settings, 19 * 60, 20);
    CHECK(second != first);
    auto entries = schedule_entries(settings);
    REQUIRE(entries.size() == 2);
    CHECK(entries[0].minute == 7 * 60);
    CHECK_FALSE(entries[0].event);
    entries[0].event = SunEvent::golden_hour;
    save_entry(settings, entries[0]);
    CHECK(schedule_entries(settings)[0].event == SunEvent::golden_hour);
    remove_entry(settings, first);
    CHECK(schedule_entries(settings).size() == 1);
    CHECK(add_entry(settings, 0, 10) > second);  // ids are not used again
}

TEST_CASE("a monitor follows the entry until it has its own level") {
    Settings settings;
    add_entry(settings, 60, 40);
    const ScheduleEntry entry = schedule_entries(settings)[0];
    CHECK(entry_level(settings, entry, "a") == 40);
    set_entry_level(settings, entry.id, "a", 75);
    CHECK(entry_level(settings, entry, "a") == 75);
    CHECK(entry_level(settings, entry, "b") == 40);
}

TEST_CASE("the latest clock time is in force, also from yesterday") {
    const std::vector<ScheduleEntry> entries{{1, std::nullopt, 7 * 60, 50, 0}, {2, std::nullopt, 19 * 60, 20, 0}};
    const auto noon = schedule_now(entries, kNoon, 12 * 3600, std::nullopt);
    REQUIRE(noon);
    CHECK(noon->id == 1);
    CHECK(noon->since == kNoon - 5 * 3600);
    CHECK(noon->wait_seconds == 7 * 3600);
    const auto early = schedule_now(entries, kNoon - 9 * 3600, 3 * 3600, std::nullopt);
    REQUIRE(early);
    CHECK(early->id == 2);
}

TEST_CASE("sun and clock entries work together") {
    // On the equator at longitude 0 the sun rises around 06:00 and sets around 18:00 UTC.
    const std::vector<ScheduleEntry> entries{{1, SunEvent::sunrise, 0, 60, 0}, {2, std::nullopt, 9 * 60, 80, 0},
                                             {3, SunEvent::sunset, 0, 20, 0}};
    CHECK(schedule_now(entries, kNoon - 4 * 3600, 8 * 3600, kEquator)->id == 1);
    CHECK(schedule_now(entries, kNoon, 12 * 3600, kEquator)->id == 2);
    CHECK(schedule_now(entries, kNoon + 9 * 3600, 21 * 3600, kEquator)->id == 3);
    // Without a place only the clock is left.
    CHECK(schedule_now(entries, kNoon + 9 * 3600, 21 * 3600, std::nullopt)->id == 2);
}

TEST_CASE("an empty list, or sun entries without a place, do nothing") {
    CHECK_FALSE(schedule_now({}, kNoon, 0, std::nullopt));
    CHECK_FALSE(schedule_now({{1, SunEvent::dawn, 0, 50, 0}}, kNoon, 0, std::nullopt));
}

TEST_CASE("the five sun periods of earlier versions become five entries") {
    Settings settings;
    settings.set("schedule", "mode", "sun");
    settings.set("sun", "sunrise", "55");
    settings.set("monitor:x", "night", "5");
    migrate_schedule(settings, {"x", "y"});
    const auto entries = schedule_entries(settings);
    REQUIRE(entries.size() == 5);
    CHECK(entries[0].event == SunEvent::sunrise);
    CHECK(entries[0].level == 55);
    CHECK(entries[4].event == SunEvent::night);
    CHECK(entry_level(settings, entries[4], "x") == 5);
    CHECK(settings.get_int("schedule", "enabled", 0) == 1);
    CHECK(settings.get_int("schedule", "per_monitor", 0) == 1);
    migrate_schedule(settings, {"x"});
    CHECK(schedule_entries(settings).size() == 5);
}

TEST_CASE("clock times of earlier versions are carried over, and nothing stays nothing") {
    Settings settings;
    settings.set("schedule", "mode", "clock");
    settings.set("clock", "times", "07:00,19:30");
    settings.set("clock", "level.19:30", "25");
    migrate_schedule(settings, {});
    const auto entries = schedule_entries(settings);
    REQUIRE(entries.size() == 2);
    CHECK(entries[1].minute == 19 * 60 + 30);
    CHECK(entries[1].level == 25);

    Settings fresh;
    migrate_schedule(fresh, {});
    CHECK(schedule_entries(fresh).empty());
    CHECK(fresh.get_int("schedule", "enabled", 1) == 0);
}

TEST_CASE("extra dimming belongs to 0 %, for all monitors or for one") {
    Settings settings;
    const int id = add_entry(settings, 60, 0);
    auto entry = schedule_entries(settings)[0];
    entry.shade = 30;
    save_entry(settings, entry);
    entry = schedule_entries(settings)[0];
    CHECK(entry.shade == 30);
    CHECK(entry_shade(settings, entry, "a") == 30);
    set_entry_level(settings, id, "a", 0);
    CHECK(entry_shade(settings, entry, "a") == 0);
    set_entry_level(settings, id, "b", 40);
    set_entry_shade(settings, id, "b", 70);
    CHECK(entry_level(settings, entry, "b") == 0);
    CHECK(entry_shade(settings, entry, "b") == 70);
    entry.level = 20;
    save_entry(settings, entry);
    CHECK(schedule_entries(settings)[0].shade == 0);
}

TEST_CASE("times for workdays and for the weekend") {
    CHECK(on_day(Days::weekend, 6));
    CHECK(on_day(Days::weekend, 0));
    CHECK(on_day(Days::weekend, -1));  // the day before Sunday
    CHECK_FALSE(on_day(Days::weekend, 1));
    CHECK(on_day(Days::workdays, 5));
    CHECK_FALSE(on_day(Days::workdays, 7));
    const std::vector<ScheduleEntry> entries{{1, std::nullopt, 7 * 60, 60, 0, Days::workdays}, {2, std::nullopt, 10 * 60, 40, 0, Days::weekend}};
    const auto at = [&](int weekday, int hour) { return schedule_now(entries, kNoon + (hour - 12) * 3600, hour * 3600, std::nullopt, weekday); };
    CHECK(at(1, 8)->id == 1);   // Monday morning
    CHECK(at(6, 8)->id == 1);   // Saturday, not ten yet
    CHECK(at(6, 11)->id == 2);
    CHECK(at(1, 6)->id == 2);   // Monday before seven: still Sunday's
    CHECK(at(5, 8)->wait_seconds == 26 * 3600);  // Friday at eight: until Saturday at ten
    // Alone on the list it is remembered through the days it is not for.
    const auto only = schedule_now({entries[1]}, kNoon, 12 * 3600, std::nullopt, 5);
    CHECK(only->since == kNoon - 5 * 24 * 3600 - 2 * 3600);
    CHECK(only->wait_seconds == 22 * 3600);
}

TEST_CASE("the days of an entry are kept") {
    Settings settings;
    const int id = add_entry(settings, 420, 60);
    auto entry = schedule_entries(settings).front();
    CHECK(entry.days == Days::all);
    entry.days = Days::weekend;
    save_entry(settings, entry);
    CHECK(schedule_entries(settings).front().days == Days::weekend);
    remove_entry(settings, id);
    CHECK(settings.get(entry_section(id), "days").empty());
}

TEST_CASE("day and night begin where the night light and the theme change") {
    Settings settings;
    const int day = add_phase(settings, Phase::day, 80), night = add_phase(settings, Phase::night, 30);
    auto entries = schedule_entries(settings);
    REQUIRE(entries.size() == 2);
    CHECK(entries[0].phase == Phase::day);
    CHECK(entries[0].event == SunEvent::sunrise);
    CHECK(entries[1].event == SunEvent::sunset_start);
    settings.set("daynight", "source", "clock");
    settings.set("daynight", "night", "21:30");
    entries = schedule_entries(settings);
    CHECK_FALSE(entries[0].event);
    CHECK(entries[0].minute == 7 * 60);
    CHECK(entries[1].minute == 21 * 60 + 30);
    CHECK(entries[1].level == 30);
    CHECK(schedule_now(entries, kNoon, 12 * 3600, std::nullopt)->id == day);
    CHECK(schedule_now(entries, kNoon + 10 * 3600, 22 * 3600, std::nullopt)->id == night);
    entries[1].level = 25;
    save_entry(settings, entries[1]);
    CHECK(schedule_entries(settings)[1].phase == Phase::night);
}

TEST_CASE("a single time that is still to come does not count from yesterday") {
    const std::int64_t midnight = kNoon - 12 * 3600;
    const auto counts = [&](std::vector<ScheduleEntry> entries) { return counts_at_once(entries, *schedule_now(entries, kNoon, 12 * 3600, std::nullopt), midnight); };
    CHECK_FALSE(counts({{1, std::nullopt, 16 * 60, 100, 0}}));
    CHECK(counts({{1, std::nullopt, 9 * 60, 100, 0}}));
    CHECK(counts({{1, std::nullopt, 16 * 60, 100, 0}, {2, std::nullopt, 19 * 60, 40, 0}}));
    CHECK(counts({{1, std::nullopt, 16 * 60, 100, 0, Days::all, Phase::day}}));
}
