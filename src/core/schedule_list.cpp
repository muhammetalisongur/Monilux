#include "core/schedule_list.h"

#include <algorithm>
#include <charconv>

#include "core/clock_schedule.h"
#include "core/schedule.h"

namespace monilux {
namespace {

constexpr std::int64_t kDay = 24 * 60 * 60;
constexpr const char* kEventNames[kSunEvents] = {"dawn", "sunrise", "solar_noon", "golden_hour", "sunset_start",
                                                 "sunset", "dusk", "night"};

std::vector<int> numbers(const std::string& text) {
    std::vector<int> ids;
    for (std::size_t start = 0; start < text.size();) {
        const std::size_t end = std::min(text.find(',', start), text.size());
        int id = 0;
        const auto parsed = std::from_chars(text.data() + start, text.data() + end, id);
        if (parsed.ec == std::errc() && id > 0 && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
        start = end + 1;
    }
    return ids;
}

void store_ids(Settings& settings, const std::vector<int>& ids) {
    std::string text;
    for (const int id : ids) text += (text.empty() ? "" : ",") + std::to_string(id);
    settings.set("schedule", "entries", text.empty() ? "none" : text);
}

// Where day or night begins, by the source the night light and the theme use as well.
void place_phase(const Settings& settings, ScheduleEntry& entry) {
    const bool day = entry.phase == Phase::day;
    entry.event.reset();
    if (settings.get("daynight", "source", "sun") == "sun") entry.event = day ? SunEvent::sunrise : SunEvent::sunset_start;
    else entry.minute = parse_time(settings.get("daynight", day ? "day" : "night")).value_or(day ? 7 * 60 : 19 * 60);
}

std::vector<int> entry_ids(const Settings& settings) { return numbers(settings.get("schedule", "entries")); }

}  // namespace

bool on_day(Days days, int weekday) {
    const int day = (weekday % 7 + 7) % 7;
    return days == Days::all || (day == 0 || day == 6) == (days == Days::weekend);
}

std::string entry_section(int id) { return "entry:" + std::to_string(id); }

std::vector<ScheduleEntry> schedule_entries(const Settings& settings) {
    std::vector<ScheduleEntry> entries;
    for (const int id : entry_ids(settings)) {
        const std::string section = entry_section(id);
        ScheduleEntry entry;
        entry.id = id;
        const std::string when = settings.get(section, "when");
        for (int i = 0; i < kSunEvents; ++i) {
            if (when == kEventNames[i]) entry.event = static_cast<SunEvent>(i);
        }
        entry.minute = parse_time(settings.get(section, "time")).value_or(12 * 60);
        entry.phase = when == "day_start" ? Phase::day : when == "night_start" ? Phase::night : Phase::none;
        if (entry.phase != Phase::none) place_phase(settings, entry);
        entry.level = std::clamp(settings.get_int(section, "level", 50), 0, 100);
        entry.shade = entry.level > 0 ? 0 : std::clamp(settings.get_int(section, "shade", 0), 0, 100);
        const std::string days = settings.get(section, "days");
        entry.days = days == "workdays" ? Days::workdays : days == "weekend" ? Days::weekend : Days::all;
        entries.push_back(entry);
    }
    return entries;
}

void save_entry(Settings& settings, const ScheduleEntry& entry) {
    const std::string section = entry_section(entry.id);
    settings.set(section, "when", entry.phase == Phase::day ? "day_start" : entry.phase == Phase::night ? "night_start" : entry.event ? kEventNames[static_cast<int>(*entry.event)] : "clock");
    settings.set(section, "time", format_time(entry.minute));
    settings.set(section, "days", entry.days == Days::workdays ? "workdays" : entry.days == Days::weekend ? "weekend" : "");
    settings.set(section, "level", std::to_string(entry.level));
    settings.set(section, "shade", entry.level == 0 && entry.shade > 0 ? std::to_string(entry.shade) : "");
}

int add_entry(Settings& settings, int minute, int level) {
    auto ids = entry_ids(settings);
    int id = settings.get_int("schedule", "next", 1);
    for (const int used : ids) id = std::max(id, used + 1);
    ids.push_back(id);
    store_ids(settings, ids);
    settings.set("schedule", "next", std::to_string(id + 1));
    save_entry(settings, {id, std::nullopt, minute, level, 0});
    return id;
}

int add_phase(Settings& settings, Phase phase, int level) {
    ScheduleEntry entry;
    entry.id = add_entry(settings, phase == Phase::day ? 7 * 60 : 19 * 60, level);
    entry.minute = phase == Phase::day ? 7 * 60 : 19 * 60;
    entry.level = level;
    entry.phase = phase;
    save_entry(settings, entry);
    return entry.id;
}

void remove_entry(Settings& settings, int id) {
    auto ids = entry_ids(settings);
    std::erase(ids, id);
    store_ids(settings, ids);
    // Its section is left empty; ids are never used again.
    for (const char* key : {"when", "time", "days", "level", "shade"}) settings.set(entry_section(id), key, "");
}

int entry_level(const Settings& settings, const ScheduleEntry& entry, const std::string& monitor) {
    return std::clamp(settings.get_int(entry_section(entry.id), "level:" + monitor, entry.level), 0, 100);
}

void set_entry_level(Settings& settings, int id, const std::string& monitor, int level) {
    settings.set(entry_section(id), "level:" + monitor, std::to_string(level));
}

int entry_shade(const Settings& settings, const ScheduleEntry& entry, const std::string& monitor) {
    if (entry_level(settings, entry, monitor) > 0) return 0;
    const std::string section = entry_section(entry.id);
    if (settings.get(section, "level:" + monitor).empty()) return entry.shade;
    return std::clamp(settings.get_int(section, "shade:" + monitor, 0), 0, 100);
}

void set_entry_shade(Settings& settings, int id, const std::string& monitor, int shade) {
    if (shade > 0) set_entry_level(settings, id, monitor, 0);
    settings.set(entry_section(id), "shade:" + monitor, shade > 0 ? std::to_string(shade) : "");
}

void migrate_schedule(Settings& settings, const std::vector<std::string>& monitors) {
    if (!settings.get("schedule", "entries").empty()) return;
    std::string mode = settings.get("schedule", "mode");
    if (mode.empty()) mode = settings.get_int("sun", "enabled", 0) ? "sun" : "off";

    bool per_monitor = false;
    const auto own_levels = [&](int id, const std::string& key) {
        for (const std::string& monitor : monitors) {
            const int level = settings.get_int("monitor:" + monitor, key, -1);
            if (level < 0) continue;
            set_entry_level(settings, id, monitor, level);
            per_monitor = true;
        }
    };
    const bool clock = mode == "clock" || (mode == "off" && !settings.get("clock", "times").empty());
    if (clock) {
        for (const int minute : parse_times(settings.get("clock", "times"))) {
            const std::string time = format_time(minute);
            own_levels(add_entry(settings, minute, settings.get_int("clock", "level." + time, 50)), "clock." + time);
        }
    } else if (mode == "sun" || !settings.get("sun", "latitude").empty()) {
        constexpr SunEvent events[kPeriods] = {SunEvent::sunrise, SunEvent::solar_noon, SunEvent::sunset_start,
                                               SunEvent::dusk, SunEvent::night};
        for (int p = 0; p < kPeriods; ++p) {
            const auto period = static_cast<Period>(p);
            const int id = add_entry(settings, 12 * 60, settings.get_int("sun", period_key(period), default_level(period)));
            auto entry = schedule_entries(settings).back();
            entry.event = events[p];
            save_entry(settings, entry);
            own_levels(id, period_key(period));
        }
    }
    if (settings.get("schedule", "entries").empty()) settings.set("schedule", "entries", "none");
    settings.set("schedule", "per_monitor", per_monitor ? "1" : "0");
    settings.set("schedule", "enabled", mode == "off" ? "0" : "1");
}

bool counts_at_once(const std::vector<ScheduleEntry>& entries, const ScheduleNow& now, std::int64_t midnight) {
    return entries.size() > 1 || now.since >= midnight ||
           std::any_of(entries.begin(), entries.end(), [&](const ScheduleEntry& entry) { return entry.id == now.id && entry.phase != Phase::none; });
}

std::optional<ScheduleNow> schedule_now(const std::vector<ScheduleEntry>& entries, std::int64_t now, int second_of_day,
                                        std::optional<SchedulePlace> place, int weekday) {
    std::optional<ScheduleNow> result;
    std::optional<std::int64_t> next;
    const auto consider = [&](int id, std::int64_t start) {
        if (start <= now) {
            if (!result || start >= result->since) result = ScheduleNow{id, start, 0};
        } else if (!next || start < *next) {
            next = start;
        }
    };
    const std::int64_t midnight = now - second_of_day;
    for (const ScheduleEntry& entry : entries) {
        // One that is not for every day may have started, or start next, days away.
        const int reach = entry.days == Days::all ? 2 : 8;
        if (!entry.event) {
            const std::int64_t today = now - second_of_day + entry.minute * 60;
            for (int day = -reach; day <= reach; ++day) {
                if (on_day(entry.days, weekday + day)) consider(entry.id, today + day * kDay);
            }
            continue;
        }
        if (!place) continue;
        for (int day = -reach; day <= reach; ++day) {
            if (auto start = sun_event(*entry.event, now + day * kDay, place->latitude, place->longitude)) {
                if (*entry.event <= SunEvent::sunrise) *start += place->offsets.sunrise * 60;
                else if (*entry.event >= SunEvent::golden_hour) *start += place->offsets.sunset * 60;
                const auto away = static_cast<int>((*start - midnight + 100 * kDay) / kDay - 100);  // rounded down
                if (on_day(entry.days, weekday + away)) consider(entry.id, *start);
            }
        }
    }
    if (result) result->wait_seconds = next ? std::max<std::int64_t>(*next - now, 1) : kDay;
    return result;
}

}  // namespace monilux
