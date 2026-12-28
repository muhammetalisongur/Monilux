// The list of automatic brightness changes: applying them and their page.
#include "app/controller.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>

#include "app/language.h"
#include "core/event_log.h"
#include "core/clock_schedule.h"
#include "core/schedule.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr int kRampSteps = 20;  // three seconds
constexpr int kGradual[] = {0, 1, 15, 30, 60};  // off, some seconds, minutes
constexpr const char* kEventLabels[kSunEvents] = {"dawn",         "sunrise", "solar_noon", "golden_hour",
                                                  "sunset_start", "sunset",  "dusk",       "night"};

Item make(Item::Kind kind, const std::wstring& id, std::wstring label = {}) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

std::int64_t unix_now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

// Minutes after local midnight of a Unix time.
std::optional<int> local_minute(std::int64_t when) {
    const std::time_t time = when;
    std::tm local{};
    if (localtime_s(&local, &time) != 0) return std::nullopt;
    return local.tm_hour * 60 + local.tm_min;
}

}  // namespace

bool Controller::schedule_on() const { return has(Feature::schedule) && settings_.get_int("schedule", "enabled", 0) != 0; }

std::optional<SchedulePlace> Controller::schedule_place() const {
    const auto at = position();
    if (!at) return std::nullopt;
    return SchedulePlace{at->latitude, at->longitude,
                         {settings_.get_int("sun", "offset_sunrise", 0), settings_.get_int("sun", "offset_sunset", 0)}};
}

std::optional<ScheduleNow> Controller::schedule_state(const std::vector<ScheduleEntry>& entries) const {
    SYSTEMTIME local;
    GetLocalTime(&local);
    return schedule_now(entries, unix_now(), local.wHour * 3600 + local.wMinute * 60 + local.wSecond, schedule_place(), local.wDayOfWeek);
}

// Returns the seconds until the next level change.
std::int64_t Controller::apply_brightness() {
    constexpr std::int64_t kLongest = 6 * 3600;
    std::int64_t wait = kLongest;
    // With the schedule off the timer still runs, for the day and night icon.
    if (const auto sun = current_sun(); sun && sun->next) wait = *sun->next - unix_now() + 2;
    if (!schedule_on()) stop_slow();
    if (paused_ && paused_until_) {
        if (const std::int64_t left = paused_until_ - unix_now(); left > 0) wait = std::min(wait, left + 1);
        else {
            end_hold();
            flyout_.update(rows(), linked_);
            settings_window_.refresh();
        }
    }
    if (!schedule_on() || paused_) return wait;

    const auto entries = schedule_entries(settings_);
    const auto state = schedule_state(entries);
    if (!state) return wait;
    wait = std::min(wait, state->wait_seconds);
    const std::int64_t applied = std::strtoll(settings_.get("schedule", "applied", "0").c_str(), nullptr, 10);
    if (!state_.monitors.empty() && preset_due(state->since, applied, locked_)) {
        settings_.set("schedule", "gliding", "");
        SYSTEMTIME local;
        GetLocalTime(&local);
        const std::int64_t midnight = unix_now() - (local.wHour * 3600 + local.wMinute * 60 + local.wSecond);
        for (const ScheduleEntry& entry : entries) {
            if (entry.id == state->id && (applied || counts_at_once(entries, *state, midnight))) apply_entry(entry, state->since);
        }
        settings_.set("schedule", "applied", std::to_string(state->since));
        settings_.set("schedule", "applied_id", std::to_string(state->id));
        settings_.set("schedule", "gliding", slow_.empty() ? "" : std::to_string(state->since));
        save_settings(settings_);
    } else if (!state_.monitors.empty() && !locked_ && slow_.empty() && !settings_.get("schedule", "gliding").empty()) {
        // Monilux was closed on the way: on from here, in the time that is left.
        for (const ScheduleEntry& entry : entries) {
            if (entry.id == state->id) apply_entry(entry, state->since);
        }
        if (slow_.empty()) stop_slow();
    }
    if (!slow_.empty() && !locked_) wait = std::min(wait, step_slow());
    return wait;
}

void Controller::apply_entry(const ScheduleEntry& entry, std::int64_t since) {
    log_event("schedule: " + std::to_string(entry.level) + " %, dimming " + std::to_string(entry.shade));
    active_profile_ = 0;
    const bool own = settings_.get_int("schedule", "per_monitor", 0) != 0;
    cancel_ramp();
    slow_.clear();
    gate_.changed();
    for (const MonitorState& monitor : state_.monitors) {
        const std::string id = narrow(monitor.id);
        // Changed by hand on the way, before Monilux was closed.
        if (const std::string way = settings_.get("schedule", "gliding"); !way.empty() && settings_.get(monitor_section(monitor.id), "kept") == way) continue;
        const Level level = own ? Level{entry_level(settings_, entry, id), entry_shade(settings_, entry, id)} : Level{entry.level, entry.shade};
        const int target = on_scale(level), now = on_scale({monitor.percent, shade_of(monitor)});
        if (target != now) ramp_.push_back({monitor.id, now, target});
    }
    slow_start_ = unix_now();
    slow_end_ = since + gradual_minutes() * 60;
    if (!schedule_at_once_ && !ramp_.empty() && slow_end_ > slow_start_) {
        for (const Ramp& way : ramp_) slow_.push_back({way.id, way.from, way.to, way.from});
        slow_common_ = entry.level;
        ramp_.clear();
        return;
    }
    ramp_step_ = 0;
    ramp_common_ = entry.level;
    if (settings_.get_int("schedule", "gradual", 0) && !ramp_.empty()) {
        SetTimer(window_, kRampTimer, kRampStepMs, nullptr);
    } else {
        ramp_step_ = kRampSteps - 1;
        step_ramp();
    }
}

// One step of the way to the new levels; the last one arrives exactly.
void Controller::step_ramp() {
    ++ramp_step_;
    gate_.changed();
    for (const Ramp& ramp : ramp_) {
        for (MonitorState& monitor : state_.monitors) {
            if (monitor.id != ramp.id) continue;
            set_level(monitor, ramp.from + (ramp.to - ramp.from) * ramp_step_ / kRampSteps);
        }
    }
    const bool done = ramp_step_ >= kRampSteps;
    if (done) {
        if (ramp_common_ >= 0) move_panel(ramp_common_);
        cancel_ramp();
    }
    update_icon();
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
}

int Controller::gradual_minutes() const {
    const int value = settings_.get_int("schedule", "gradual", 0);
    return value > 1 ? std::min(value, 180) : 0;
}

// A monitor whose level was changed by anything else keeps it. What only borrows the levels, like
// dimming when idle, has given them back before the schedule runs again.
std::int64_t Controller::step_slow() {
    const std::int64_t now = unix_now();
    std::int64_t wait = std::max<std::int64_t>(1, slow_end_ - now);
    bool moved = false;
    const std::size_t before = slow_.size();
    std::erase_if(slow_, [&](Slow& way) {
        const auto monitor = std::find_if(state_.monitors.begin(), state_.monitors.end(), [&](const auto& found) { return found.id == way.id; });
        if (monitor == state_.monitors.end()) return false;  // may come back
        if (on_scale({monitor->percent, shade_of(*monitor)}) != way.last) {
            settings_.set(monitor_section(way.id), "kept", settings_.get("schedule", "gliding"));
            return true;
        }
        const int level = glide_level(way.from, way.to, slow_start_, slow_end_, now);
        if (level != way.last) {
            gate_.changed();
            set_level(*monitor, level);
            way.last = on_scale({monitor->percent, shade_of(*monitor)});
            moved = true;
        }
        wait = std::min(wait, glide_wait(way.from, way.to, slow_start_, slow_end_, now));
        return false;
    });
    if (slow_.size() != before) {
        slow_common_ = -1;
        save_settings(settings_);
    }
    if (now >= slow_end_ && slow_common_ >= 0) move_panel(slow_common_);
    if (now >= slow_end_ || slow_.empty()) stop_slow();
    if (moved) {
        update_icon();
        flyout_.update(rows(), linked_);
        settings_window_.refresh();
    }
    return wait;
}

void Controller::stop_slow() {
    slow_.clear();
    if (settings_.get("schedule", "gliding").empty()) return;
    settings_.set("schedule", "gliding", "");
    save_settings(settings_);
}

// A change by hand ends a gradual one where it is.
void Controller::cancel_ramp() {
    KillTimer(window_, kRampTimer);
    ramp_.clear();
}

void Controller::settle_schedule(bool keep_levels) {
    const auto entries = schedule_entries(settings_);
    const auto state = schedule_state(entries);
    const std::string id = state ? std::to_string(state->id) : "";
    if (settings_.get("schedule", "applied_id") != id) stop_slow();  // it was on the way to another one
    const bool phase = state && std::any_of(entries.begin(), entries.end(), [&](const ScheduleEntry& entry) { return entry.id == state->id && entry.phase != Phase::none; });
    if (phase && !keep_levels && settings_.get("schedule", "applied_id") != id) {
        settings_.set("schedule", "applied", "0");
    } else {
        settings_.set("schedule", "applied", std::to_string(state ? state->since : 0));
        settings_.set("schedule", "applied_id", id);
    }
    save_settings(settings_);
}

void Controller::schedule_edited() {
    settle_schedule(false);
    schedule_at_once_ = true;
    run_schedule();
    schedule_at_once_ = false;
}

// The one of now begins with the brightness there is, so that nothing jumps.
void Controller::start_phases() {
    // Without a place the sun says nothing: the clock works from the first moment.
    if (settings_.get("daynight", "source").empty() && !position()) settings_.set("daynight", "source", "clock");
    const auto now = day_night();
    const bool night = now && now->night;
    add_phase(settings_, Phase::day, night ? 80 : linked_level());
    add_phase(settings_, Phase::night, night ? linked_level() : 40);
    settle_schedule(true);
}

void Controller::show_entry_level(int id) {
    if (!schedule_on() || paused_ || locked_ || dimmed_ || held_ || focus_ || presenting_) return;
    if (settings_.get("schedule", "applied_id") != std::to_string(id)) return;
    const auto entries = schedule_entries(settings_);
    const auto entry = std::find_if(entries.begin(), entries.end(), [&](const ScheduleEntry& found) { return found.id == id; });
    if (entry == entries.end() || entry->phase == Phase::none) return;
    const bool own = settings_.get_int("schedule", "per_monitor", 0) != 0;
    active_profile_ = 0;
    cancel_ramp();
    stop_slow();
    gate_.changed();
    for (MonitorState& monitor : state_.monitors) {
        const std::string name = narrow(monitor.id);
        const int target = on_scale(own ? Level{entry_level(settings_, *entry, name), entry_shade(settings_, *entry, name)} : Level{entry->level, entry->shade});
        if (target != on_scale({monitor.percent, shade_of(monitor)})) set_level(monitor, target);
    }
    if (!own) move_panel(entry->level);
    update_icon();
    flyout_.update(rows(), linked_);
}

std::vector<std::wstring> Controller::hold_options() const {
    return {tr("hold_none"), duration_text(60), duration_text(180), tr("hold_morning"), tr("hold_resumed")};
}

void Controller::hold_schedule(int choice) {
    end_hold();
    if (choice > 0) {
        SYSTEMTIME local;
        GetLocalTime(&local);
        const std::int64_t length = choice == 1 ? 3600 : choice == 2 ? 3 * 3600 : choice == 3 ? until_morning(local.wHour * 3600 + local.wMinute * 60 + local.wSecond) : 0;
        paused_ = true;
        hold_choice_ = choice;
        paused_until_ = length ? unix_now() + length : 0;
        if (paused_until_) {  // still true after a restart
            settings_.set("schedule", "hold", std::to_string(choice));
            settings_.set("schedule", "hold_until", std::to_string(paused_until_));
        }
        save_settings(settings_);
        cancel_ramp();
    }
    run_schedule();  // resumed: what fell due meanwhile
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
}

void Controller::end_hold() {
    paused_ = false;
    hold_choice_ = 0;
    paused_until_ = 0;
    if (settings_.get("schedule", "hold_until").empty()) return;
    settings_.set("schedule", "hold", "");
    settings_.set("schedule", "hold_until", "");
    save_settings(settings_);
}

std::wstring Controller::hold_text() const {
    if (!paused_) return tr("pause_schedule");
    return paused_until_ ? tr("hold_until") + L" " + clock_of(paused_until_) : tr("hold_on");
}

HMENU Controller::hold_menu(UINT first_command) const {
    HMENU menu = CreatePopupMenu();
    if (!menu) return nullptr;
    UINT command = first_command;
    for (const std::wstring& option : hold_options()) {
        const bool now = static_cast<int>(command - first_command) == hold_choice_;
        AppendMenuW(menu, MF_STRING | (now ? MF_CHECKED : 0u), command++, option.c_str());
    }
    return menu;
}

void Controller::schedule_rows(std::vector<Item>& items) {
    light_rows(items);
    if (!has(Feature::schedule)) return;
    Item enabled = make(Item::Kind::toggle, L"schedule.enabled", tr("schedule_auto"));
    enabled.on = schedule_on();
    if (!enabled.on) enabled.detail = tr("schedule_off");
    enabled.icon = L'\uE787';
    enabled.toggled = [this](bool on) {
        settings_.set("schedule", "enabled", on ? "1" : "0");
        if (on && light_on()) {
            settings_.set("light", "auto", "0");
            watch_room_light();
        }
        end_hold();
        cancel_ramp();
        settings_.set("schedule", "applied", "0");
        settings_.set("schedule", "applied_id", "");
        if (on && schedule_entries(settings_).empty()) start_phases();
        save_settings(settings_);
        schedule_at_once_ = true;
        run_schedule();
        schedule_at_once_ = false;
    };
    items.push_back(enabled);
    if (!enabled.on) return;

    const auto entries = schedule_entries(settings_);
    Item phases = make(Item::Kind::toggle, L"schedule.phases", tr("day_levels"));
    phases.joined = true;
    phases.on = std::any_of(entries.begin(), entries.end(), [](const ScheduleEntry& entry) { return entry.phase != Phase::none; });
    phases.toggled = [this](bool on) {
        if (on) return start_phases(), run_schedule();
        for (const ScheduleEntry& entry : schedule_entries(settings_)) {
            if (entry.phase != Phase::none) remove_entry(settings_, entry.id);
        }
        schedule_edited();
    };
    items.push_back(phases);
    for (const Phase phase : {Phase::day, Phase::night}) {
        for (const ScheduleEntry& entry : entries) {
            if (entry.phase == phase) level_rows(items, entry);
        }
    }

    Item pause = make(Item::Kind::choice, L"schedule.pause", tr("pause_schedule"));
    pause.detail = paused_ ? hold_text() : tr("pause_schedule_detail");
    pause.joined = true;
    pause.options = hold_options();
    pause.selected = hold_choice_;
    pause.changed = [this](int chosen) { hold_schedule(chosen); };
    items.push_back(pause);

    entry_rows(items);

    const bool sun = std::any_of(entries.begin(), entries.end(), [](const ScheduleEntry& entry) { return entry.event.has_value(); });

    // What few people change stays folded away.
    if (section(items, L"schedule.more", tr("options"), schedule_summary(), L'\uE713')) {
        const std::size_t from = items.size();
        if (state_.monitors.size() > 1) {
            items.push_back(toggle(L"schedule.per_monitor", "per_monitor", "schedule", "per_monitor", false, [this] {
                settings_.set("schedule", "applied_id", "");
                schedule_edited();
            }));
        }
        Item gradual = make(Item::Kind::choice, L"schedule.gradual", tr("gradual"));
        gradual.detail = tr("gradual_detail");
        const int value = settings_.get_int("schedule", "gradual", 0);
        for (const int known : kGradual) {
            if (value >= known) gradual.selected = static_cast<int>(gradual.options.size());
            gradual.options.push_back(known == 0 ? tr("state_off") : known == 1 ? tr("gradual_seconds") : duration_text(known));
        }
        gradual.changed = [this](int chosen) {
            store("schedule", "gradual", std::to_string(kGradual[std::clamp(chosen, 0, static_cast<int>(std::size(kGradual)) - 1)]));
            if (slow_.empty()) return;
            settings_.set("schedule", "applied", "0");  // on the way: there at once
            schedule_at_once_ = true;
            run_schedule();
            schedule_at_once_ = false;
        };
        items.push_back(gradual);
        Item full = toggle(L"pause", "pause_fullscreen", "general", "pause_fullscreen", true, [this] { run_schedule(); });
        full.detail = tr("pause_fullscreen_detail");
        items.push_back(full);
        if (sun && position()) {
            const auto offset = [&](const wchar_t* id, const char* label, const char* key) {
                Item field = make(Item::Kind::field, id, tr(label) + L": " + tr("offsets"));
                field.field_kind = FieldKind::number;
                field.value = std::to_wstring(settings_.get_int("sun", key, 0));
                field.submitted = [this, key = std::string(key), shown = field.value](const std::wstring& text) {
                    if (text == shown) return;
                    store("sun", key, std::to_string(std::clamp(static_cast<int>(std::wcstol(text.c_str(), nullptr, 10)), -180, 180)));
                    schedule_edited();
                    settings_window_.refresh();
                };
                items.push_back(field);
            };
            offset(L"offset.sunrise", "sunrise", "offset_sunrise");
            offset(L"offset.sunset", "sunset", "offset_sunset");
            items.push_back(make(Item::Kind::note, L"offset.note", tr("offset_detail")));
        }
        join(items, from);
    }
}

// The options that are on, in a line.
std::wstring Controller::schedule_summary() const {
    std::wstring summary;
    const auto add = [&](bool on, const char* label) {
        if (on) summary += (summary.empty() ? L"" : L"  \u00B7  ") + tr(label);
    };
    add(settings_.get_int("schedule", "per_monitor", 0) != 0 && state_.monitors.size() > 1, "per_monitor");
    add(settings_.get_int("schedule", "gradual", 0) != 0, "gradual");
    add(settings_.get_int("general", "pause_fullscreen", 1) != 0, "pause_fullscreen");
    return summary;
}

// The level of an entry: one for all monitors or one for each.
void Controller::level_rows(std::vector<Item>& items, const ScheduleEntry& entry) {
    const std::wstring suffix = L"." + std::to_wstring(entry.id);
    const bool phase = entry.phase != Phase::none;
    const std::wstring name = tr(entry.phase == Phase::day ? "level_day" : entry.phase == Phase::night ? "level_night" : "brightness");
    const bool dims = has(Feature::dimming);
    if (settings_.get_int("schedule", "per_monitor", 0) == 0 || state_.monitors.size() < 2) {
        Item level = make(Item::Kind::slider, L"entry.level" + suffix, name);
        level.joined = true;
        level.level = entry.level;
        level.changed = [this, phase, entry = entry](int value) mutable {
            // Of day and night the dimming is only there at 0 %.
            const bool shaded = entry.shade > 0 && value > 0, zero = phase && (entry.level == 0) != (value == 0);
            entry.level = value;
            if (shaded) entry.shade = 0;
            save_entry(settings_, entry);
            save_settings(settings_);
            show_entry_level(entry.id);
            if (shaded || zero) settings_window_.refresh();
        };
        items.push_back(level);
        if (!dims || (phase && entry.level > 0)) return;
        Item shade = make(Item::Kind::slider, L"entry.shade" + suffix, tr("dimming"));
        shade.joined = true;
        shade.detail = phase ? name : tr("dimming_detail");
        shade.level = entry.shade;
        shade.changed = [this, entry = entry](int value) mutable {
            const bool lit = entry.level > 0 && value > 0;
            entry.shade = value;
            if (lit) entry.level = 0;
            save_entry(settings_, entry);
            save_settings(settings_);
            show_entry_level(entry.id);
            if (lit) settings_window_.refresh();
        };
        items.push_back(shade);
        return;
    }
    for (const MonitorState& monitor : state_.monitors) {
        Item level = make(Item::Kind::slider, L"entry.level" + suffix + L"." + monitor.id, monitor.label);
        level.joined = true;
        if (phase) level.detail = name;
        level.level = entry_level(settings_, entry, narrow(monitor.id));
        level.changed = [this, id = entry.id, monitor = narrow(monitor.id)](int value) {
            const bool zero = settings_.get_int(entry_section(id), "level:" + monitor, -1) == 0;
            set_entry_level(settings_, id, monitor, value);
            if (value > 0) set_entry_shade(settings_, id, monitor, 0);
            save_settings(settings_);
            show_entry_level(id);
            if (zero != (value == 0)) settings_window_.refresh();  // its dimming comes or goes
        };
        items.push_back(level);
        if (!dims || monitor.software || level.level > 0) continue;
        Item shade = make(Item::Kind::slider, L"entry.shade" + suffix + L"." + monitor.id, tr("dimming"));
        shade.joined = true;
        shade.detail = monitor.label;
        shade.level = entry_shade(settings_, entry, narrow(monitor.id));
        shade.changed = [this, id = entry.id, monitor = narrow(monitor.id)](int value) {
            set_entry_level(settings_, id, monitor, 0);
            set_entry_shade(settings_, id, monitor, value);
            save_settings(settings_);
            show_entry_level(id);
        };
        items.push_back(shade);
    }
}

// One card per time the user added, in the order they happen today.
void Controller::entry_rows(std::vector<Item>& items) {
    const auto place = schedule_place();
    const std::int64_t now = unix_now();
    // Today's time of a moment of the sun, offsets included.
    const auto event_minute = [&](SunEvent event) -> std::optional<int> {
        if (!place) return std::nullopt;
        auto start = sun_event(event, now, place->latitude, place->longitude);
        if (!start) return std::nullopt;
        if (event <= SunEvent::sunrise) *start += place->offsets.sunrise * 60;
        else if (event >= SunEvent::golden_hour) *start += place->offsets.sunset * 60;
        return local_minute(*start);
    };
    std::vector<std::wstring> choices;
    for (int i = 0; i < kSunEvents; ++i) {
        std::wstring name = tr(kEventLabels[i]);
        if (const auto minute = event_minute(static_cast<SunEvent>(i))) name += L" (" + clock_text(*minute) + L")";
        choices.push_back(std::move(name));
    }
    choices.push_back(tr("at_clock"));

    auto entries = schedule_entries(settings_);
    std::erase_if(entries, [](const ScheduleEntry& entry) { return entry.phase != Phase::none; });
    const auto minute_of = [&](const ScheduleEntry& entry) {
        return entry.event ? event_minute(*entry.event).value_or(24 * 60) : entry.minute;
    };
    std::stable_sort(entries.begin(), entries.end(),
                     [&](const ScheduleEntry& a, const ScheduleEntry& b) { return minute_of(a) < minute_of(b); });

    const bool own = settings_.get_int("schedule", "per_monitor", 0) != 0 && state_.monitors.size() > 1;
    for (const ScheduleEntry& entry : entries) {
        const std::wstring suffix = L"." + std::to_wstring(entry.id);
        const int minute = minute_of(entry);
        std::wstring summary = entry.event ? tr(kEventLabels[static_cast<int>(*entry.event)]) : tr("at_clock");
        std::wstring levels;
        if (own) {
            for (const MonitorState& monitor : state_.monitors) {
                levels += (levels.empty() ? L"" : L" / ") + level_text(entry_level(settings_, entry, narrow(monitor.id)), entry_shade(settings_, entry, narrow(monitor.id)));
            }
        } else {
            levels = level_text(entry.level, entry.shade);
        }
        if (entry.days != Days::all) summary += L"  ·  " + tr(entry.days == Days::workdays ? "days_work" : "days_weekend");
        summary += L"  ·  " + levels;
        if (entry.event && !place) summary = tr("needs_location");
        if (!section(items, L"entry" + suffix, minute < 24 * 60 ? clock_text(minute) : L"--:--", summary, entry.event ? L'\uE706' : L'\uE823')) continue;

        Item when = make(Item::Kind::choice, L"entry.when" + suffix, tr("when"));
        when.joined = true;
        when.options = choices;
        when.selected = entry.event ? static_cast<int>(*entry.event) : kSunEvents;
        when.changed = [this, entry = entry](int index) mutable {
            // A moment of the sun becomes, as a clock time, the time it is today.
            if (index >= kSunEvents && entry.event) {
                if (const auto place_now = schedule_place()) {
                    if (const auto start = sun_event(*entry.event, unix_now(), place_now->latitude, place_now->longitude)) {
                        entry.minute = local_minute(*start).value_or(entry.minute);
                    }
                }
            }
            entry.event = index < kSunEvents ? std::optional(static_cast<SunEvent>(index)) : std::nullopt;
            save_entry(settings_, entry);
            schedule_edited();
        };
        items.push_back(when);

        if (!entry.event) {
            Item time = make(Item::Kind::time, L"entry.time" + suffix, tr("time"));
            time.joined = true;
            time.selected = entry.minute;
            time.value = clock_text(entry.minute);
            time.changed = [this, entry = entry](int chosen) mutable {
                entry.minute = chosen;
                save_entry(settings_, entry);
                schedule_edited();
            };
            items.push_back(time);
        }
        Item days = make(Item::Kind::choice, L"entry.days" + suffix, tr("days"));
        days.joined = true;
        days.options = {tr("days_all"), tr("days_work"), tr("days_weekend")};
        days.selected = static_cast<int>(entry.days);
        days.changed = [this, entry = entry](int chosen) mutable {
            entry.days = static_cast<Days>(std::clamp(chosen, 0, 2));
            save_entry(settings_, entry);
            schedule_edited();
        };
        items.push_back(days);

        level_rows(items, entry);
        Item remove = make(Item::Kind::action, L"entry.remove" + suffix);
        remove.joined = true;
        remove.button = tr("remove");
        remove.quiet = true;
        remove.clicked = [this, id = entry.id] {
            remove_entry(settings_, id);
            schedule_edited();
        };
        items.push_back(remove);
    }
    Item add = make(Item::Kind::action, L"time.add", tr("add_time"));
    add.anywhere = true;
    add.button = tr("add");
    add.icon = L'\uE710';
    add.quiet = true;
    add.clicked = [this] {
        SYSTEMTIME local;
        GetLocalTime(&local);
        // Opened at once: what was added is what is edited next.
        open_.clear();
        open_.insert(L"entry." + std::to_wstring(add_entry(settings_, (local.wHour + 1) % 24 * 60, linked_level())));
        schedule_edited();
    };
    items.push_back(add);
}

}  // namespace monilux
