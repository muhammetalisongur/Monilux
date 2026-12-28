#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/settings.h"
#include "core/sun.h"

namespace monilux {

enum class Days { all, workdays, weekend };  // the weekend is Saturday and Sunday
bool on_day(Days days, int weekday);        // 0 is Sunday

// The user's list of brightness changes: each at a clock time or at a moment of the sun.
struct ScheduleEntry {
    int id = 0;
    std::optional<SunEvent> event;  // empty: the clock time below
    int minute = 12 * 60;           // local time, minutes after midnight
    int level = 50;                 // percent, for monitors without their own
    int shade = 0;                  // extra dimming, only at 0 %
    Days days = Days::all;
};

std::string entry_section(int id);  // its section in the settings file
std::vector<ScheduleEntry> schedule_entries(const Settings& settings);
void save_entry(Settings& settings, const ScheduleEntry& entry);
int add_entry(Settings& settings, int minute, int level);
void remove_entry(Settings& settings, int id);
// The two to begin with: by the sun where there is a place, else by the clock.
void start_entries(Settings& settings, bool place);
// The two by the clock, as they came: they follow the sun as soon as there is a place.
void follow_sun(Settings& settings);
// Own level of one monitor in an entry, else the entry's.
int entry_level(const Settings& settings, const ScheduleEntry& entry, const std::string& monitor);
void set_entry_level(Settings& settings, int id, const std::string& monitor, int level);
// Its extra dimming: with a level of its own only its own counts.
int entry_shade(const Settings& settings, const ScheduleEntry& entry, const std::string& monitor);
void set_entry_shade(Settings& settings, int id, const std::string& monitor, int shade);

// Builds the list from the settings of earlier versions, once. `monitors` are the sections
// that may hold their own levels, without the "monitor:" prefix.
void migrate_schedule(Settings& settings, const std::vector<std::string>& monitors);

struct ScheduleNow {
    int id = 0;                      // the entry in force
    std::int64_t since = 0;          // when it started, Unix seconds
    std::int64_t wait_seconds = 0;   // until the next one starts
};

struct SchedulePlace {
    double latitude = 0, longitude = 0;
    SunOffsets offsets;
};

// Whether what is in force really began: one of several times did, a single one that is still to
// come today did not, although it was there yesterday.
bool counts_at_once(const std::vector<ScheduleEntry>& entries, const ScheduleNow& now, std::int64_t midnight);

// `second_of_day` and `weekday` are local. Sun entries are left out without a place.
std::optional<ScheduleNow> schedule_now(const std::vector<ScheduleEntry>& entries, std::int64_t now, int second_of_day,
                                        std::optional<SchedulePlace> place, int weekday = 0);

}  // namespace monilux
