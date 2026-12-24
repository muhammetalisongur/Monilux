// The list of automatic brightness changes: applying them and their page.
#include "app/controller.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>

#include "app/language.h"
#include "core/clock_schedule.h"
#include "core/schedule.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr UINT kRampStepMs = 150;
constexpr int kRampSteps = 20;  // three seconds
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

bool Controller::schedule_on() const { return settings_.get_int("schedule", "enabled", 0) != 0; }

std::optional<SchedulePlace> Controller::schedule_place() const {
    const auto at = position();
    if (!at) return std::nullopt;
    return SchedulePlace{at->latitude, at->longitude,
                         {settings_.get_int("sun", "offset_sunrise", 0), settings_.get_int("sun", "offset_sunset", 0)}};
}

// Returns the seconds until the next level change.
std::int64_t Controller::apply_brightness() {
    constexpr std::int64_t kLongest = 6 * 3600;
    std::int64_t wait = kLongest;
    // With the schedule off the timer still runs, for the day and night icon.
    if (const auto sun = current_sun(); sun && sun->next) wait = *sun->next - unix_now() + 2;
    if (!schedule_on() || paused_) return wait;

    SYSTEMTIME local;
    GetLocalTime(&local);
    const auto entries = schedule_entries(settings_);
    const auto state =
        schedule_now(entries, unix_now(), local.wHour * 3600 + local.wMinute * 60 + local.wSecond, schedule_place());
    if (!state) return wait;
    wait = std::min(wait, state->wait_seconds);
    const std::int64_t applied = std::strtoll(settings_.get("schedule", "applied", "0").c_str(), nullptr, 10);
    if (!state_.monitors.empty() && preset_due(state->since, applied, locked_)) {
        for (const ScheduleEntry& entry : entries) {
            if (entry.id == state->id) apply_entry(entry);
        }
        settings_.set("schedule", "applied", std::to_string(state->since));
        save_settings(settings_);
    }
    return wait;
}

void Controller::apply_entry(const ScheduleEntry& entry) {
    active_profile_ = 0;
    const bool own = settings_.get_int("schedule", "per_monitor", 0) != 0;
    cancel_ramp();
    gate_.changed();
    for (const MonitorState& monitor : state_.monitors) {
        const int target = own ? entry_level(settings_, entry, narrow(monitor.id)) : entry.level;
        if (target != monitor.percent) ramp_.push_back({monitor.id, monitor.percent, target});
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
            monitor.percent = ramp.from + (ramp.to - ramp.from) * ramp_step_ / kRampSteps;
            write(monitor);
        }
    }
    const bool done = ramp_step_ >= kRampSteps;
    if (done) {
        move_panel(ramp_common_);
        cancel_ramp();
    }
    update_icon();
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
}

// A change by hand ends a gradual one where it is.
void Controller::cancel_ramp() {
    KillTimer(window_, kRampTimer);
    ramp_.clear();
}

void Controller::reapply_schedule() {
    store("schedule", "applied", "0");
    run_schedule();
}

void Controller::pause_schedule(bool paused) {
    paused_ = paused;
    if (paused) cancel_ramp();
    run_schedule();  // resumed: what fell due meanwhile
    settings_window_.refresh();
}

void Controller::sun_page(std::vector<Item>& items) {
    Item enabled = make(Item::Kind::toggle, L"schedule.enabled", tr("schedule_auto"));
    enabled.on = schedule_on();
    if (!enabled.on) enabled.detail = tr("schedule_off");
    enabled.icon = L'\uE787';
    enabled.toggled = [this](bool on) {
        settings_.set("schedule", "enabled", on ? "1" : "0");
        paused_ = false;
        cancel_ramp();
        reapply_schedule();
    };
    items.push_back(enabled);
    if (!enabled.on) return idle_rows(items);

    Item pause = make(Item::Kind::toggle, L"schedule.pause", tr("pause_schedule"));
    pause.detail = tr("pause_schedule_detail");
    pause.joined = true;
    pause.on = paused_;
    pause.toggled = [this](bool on) { pause_schedule(on); };
    items.push_back(pause);

    entry_rows(items);

    bool sun = false;
    for (const ScheduleEntry& entry : schedule_entries(settings_)) sun = sun || entry.event.has_value();
    if (sun) location_rows(items);

    // What few people change stays folded away.
    if (section(items, L"schedule.more", tr("options"), schedule_summary(), L'\uE713')) {
        const std::size_t from = items.size();
        if (state_.monitors.size() > 1) {
            items.push_back(toggle(L"schedule.per_monitor", "per_monitor", "schedule", "per_monitor", false,
                                   [this] { reapply_schedule(); }));
        }
        Item gradual = toggle(L"schedule.gradual", "gradual", "schedule", "gradual", false);
        gradual.detail = tr("gradual_detail");
        items.push_back(gradual);
        Item full = toggle(L"pause", "pause_fullscreen", "general", "pause_fullscreen", true, [this] { run_schedule(); });
        full.detail = tr("pause_fullscreen_detail");
        items.push_back(full);
        if (sun && position()) {
            const auto offset = [&](const wchar_t* id, const char* label, const char* key) {
                Item field = make(Item::Kind::field, id, tr("offsets") + L": " + tr(label));
                field.field_kind = FieldKind::number;
                field.value = std::to_wstring(settings_.get_int("sun", key, 0));
                field.submitted = [this, key = std::string(key), shown = field.value](const std::wstring& text) {
                    if (text == shown) return;
                    store("sun", key, std::to_string(std::clamp(static_cast<int>(std::wcstol(text.c_str(), nullptr, 10)), -180, 180)));
                    run_schedule();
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
    idle_rows(items);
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

// One card per entry, in the order they happen today.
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
        if (const auto minute = event_minute(static_cast<SunEvent>(i))) name += L" (" + widen(format_time(*minute)) + L")";
        choices.push_back(std::move(name));
    }
    choices.push_back(tr("at_clock"));

    auto entries = schedule_entries(settings_);
    const auto minute_of = [&](const ScheduleEntry& entry) {
        return entry.event ? event_minute(*entry.event).value_or(24 * 60) : entry.minute;
    };
    std::stable_sort(entries.begin(), entries.end(),
                     [&](const ScheduleEntry& a, const ScheduleEntry& b) { return minute_of(a) < minute_of(b); });
    if (entries.empty()) items.push_back(make(Item::Kind::note, L"times.none", tr("no_times")));

    const bool own = settings_.get_int("schedule", "per_monitor", 0) != 0 && state_.monitors.size() > 1;
    for (const ScheduleEntry& entry : entries) {
        const std::wstring suffix = L"." + std::to_wstring(entry.id);
        const int minute = minute_of(entry);
        std::wstring summary = entry.event ? tr(kEventLabels[static_cast<int>(*entry.event)]) : tr("at_clock");
        std::wstring levels;
        if (own) {
            for (const MonitorState& monitor : state_.monitors) {
                levels += (levels.empty() ? L"" : L" / ") + std::to_wstring(entry_level(settings_, entry, narrow(monitor.id))) + L"%";
            }
        } else {
            levels = std::to_wstring(entry.level) + L"%";
        }
        summary += L"  ·  " + levels;
        if (entry.event && !place) summary = tr("needs_location");
        if (!section(items, L"entry" + suffix, minute < 24 * 60 ? widen(format_time(minute)) : L"--:--", summary, entry.event ? L'\uE706' : L'\uE823')) continue;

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
            reapply_schedule();
        };
        items.push_back(when);

        if (!entry.event) {
            Item time = make(Item::Kind::time, L"entry.time" + suffix, tr("time"));
            time.joined = true;
            time.selected = entry.minute;
            time.value = widen(format_time(entry.minute));
            time.changed = [this, entry = entry](int chosen) mutable {
                entry.minute = chosen;
                save_entry(settings_, entry);
                reapply_schedule();
            };
            items.push_back(time);
        }

        if (!own) {
            Item level = make(Item::Kind::slider, L"entry.level" + suffix, tr("brightness"));
            level.joined = true;
            level.level = entry.level;
            level.changed = [this, entry = entry](int value) mutable {
                entry.level = value;
                save_entry(settings_, entry);
                save_settings(settings_);
            };
            items.push_back(level);
        } else {
            for (const MonitorState& monitor : state_.monitors) {
                Item level = make(Item::Kind::slider, L"entry.level" + suffix + L"." + monitor.id, monitor.label);
                level.joined = true;
                level.level = entry_level(settings_, entry, narrow(monitor.id));
                level.changed = [this, id = entry.id, monitor = narrow(monitor.id)](int value) {
                    set_entry_level(settings_, id, monitor, value);
                    save_settings(settings_);
                };
                items.push_back(level);
            }
        }
        Item remove = make(Item::Kind::action, L"entry.remove" + suffix);
        remove.joined = true;
        remove.button = tr("remove");
        remove.quiet = true;
        remove.clicked = [this, id = entry.id] {
            remove_entry(settings_, id);
            reapply_schedule();
        };
        items.push_back(remove);
    }
    Item add = make(Item::Kind::action, L"time.add", tr("add_time"));
    add.button = tr("add");
    add.icon = L'\uE710';
    add.quiet = true;
    add.clicked = [this] {
        SYSTEMTIME local;
        GetLocalTime(&local);
        // Opened at once: what was added is what is edited next.
        open_.clear();
        open_.insert(L"entry." + std::to_wstring(add_entry(settings_, (local.wHour + 1) % 24 * 60, linked_level())));
        reapply_schedule();
    };
    items.push_back(add);
}

}  // namespace monilux
