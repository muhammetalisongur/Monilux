// What happens without a click: keys, lock and unlock, sun periods, panel changes, location.
#include "app/controller.h"

#include <wtsapi32.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>

#include "app/language.h"
#include "core/clock_schedule.h"
#include "core/schedule.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr UINT kPanelEvent = WM_APP + 10;
constexpr UINT kPanelSync = WM_APP + 11;
constexpr UINT kLocationMessage = WM_APP + 12;
constexpr UINT kAccessMessage = WM_APP + 15;
constexpr UINT_PTR kSunTimer = 2;
constexpr UINT_PTR kRepeatTimer = 3;
constexpr UINT_PTR kSyncTimer = 4;
constexpr UINT kRepeatDelayMs = 450, kRepeatMs = 120, kSyncMs = 700;
constexpr int kMaxRepeats = 10;                 // a lost key release cannot run away
constexpr int kKeyNotches = 2;                  // one key press is 10 %
constexpr DWORD kUnlockDelayMs = 2000;
constexpr ULONGLONG kEchoMs = 1500;
constexpr std::int64_t kMaxWaitSeconds = 6 * 3600;

std::int64_t unix_now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::optional<double> parse_degrees(const std::string& text) {
    if (text.empty()) return std::nullopt;
    char* end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    return end && *end == '\0' && std::isfinite(value) ? std::optional(value) : std::nullopt;
}

}  // namespace

void Controller::start_events() {
    keys_ = std::make_unique<Keys>(window_, KeyCallbacks{
        [this](int direction) { on_brightness_key(direction); },
        [this](int direction) {
            if (!locked_) on_wheel(direction * kKeyNotches * WHEEL_DELTA);
        },
        [this] {
            if (const auto targets = power_targets(); !targets.empty()) switched_ = targets;
            if (!switched_.empty() && !locked_) monitors_.toggle_power(switched_);
        },
    });
    apply_key_settings();
    WTSRegisterSessionNotification(window_, NOTIFY_FOR_THIS_SESSION);
    run_schedule();
}

void Controller::stop_events() {
    WTSUnRegisterSessionNotification(window_);
    keys_.reset();
    for (const UINT_PTR timer : {kSunTimer, kRepeatTimer, kSyncTimer}) KillTimer(window_, timer);
}

void Controller::apply_key_settings() {
    keys_->apply(settings_.get_int("keys", "brightness", 1) != 0, parse_binding(settings_.get("keys", "up")),
                 parse_binding(settings_.get("keys", "down")), parse_binding(settings_.get("keys", "toggle")));
}

// With a panel in use Windows moves it itself and its events bring the others along.
void Controller::on_brightness_key(int direction) {
    KillTimer(window_, kRepeatTimer);
    const bool panel = state_.panel.has_value();
    if (direction == 0) {
        // At 0 % and 100 % the panel does not change, so no event arrives.
        if (panel && held_direction_) SetTimer(window_, kSyncTimer, kSyncMs, nullptr);
        held_direction_ = 0;
        return;
    }
    KillTimer(window_, kSyncTimer);
    held_direction_ = direction;
    repeats_ = 0;
    if (panel || locked_) return;
    on_wheel(direction * kKeyNotches * WHEEL_DELTA);
    SetTimer(window_, kRepeatTimer, kRepeatDelayMs, nullptr);
}

void Controller::step_levels(int notches) {
    if (locked_) return;
    gate_.changed();
    for (auto& monitor : state_.monitors) {
        monitor.percent = std::clamp(monitor.percent + notches * 5, 0, 100);
        write(monitor);
    }
    move_panel(linked_level());
    update_icon();
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
}

std::vector<std::wstring> Controller::power_targets() const {
    std::vector<std::wstring> ids;
    for (const auto& monitor : state_.monitors) {
        if (!monitor.internal && settings_.get_int(monitor_section(monitor.id), "power", 0)) ids.push_back(monitor.id);
    }
    return ids;
}

// Win+L cannot be changed; the lock is only noticed.
void Controller::on_lock(bool locked) {
    locked_ = locked;
    on_brightness_key(0);
    if (locked) {
        if (const auto targets = power_targets(); !targets.empty()) switched_ = targets;
    }
    if (!switched_.empty()) monitors_.set_power(switched_, !locked, locked ? 0 : kUnlockDelayMs);
    if (!locked) run_schedule();
}

std::optional<Position> Controller::position() const {
    const auto latitude = parse_degrees(settings_.get("sun", "latitude"));
    const auto longitude = parse_degrees(settings_.get("sun", "longitude"));
    if (!latitude || !longitude || !valid_position(*latitude, *longitude)) return std::nullopt;
    return Position{*latitude, *longitude};
}

std::optional<SunState> Controller::current_sun() const {
    const auto at = position();
    if (!at) return std::nullopt;
    return sun_state(unix_now(), at->latitude, at->longitude,
                     {settings_.get_int("sun", "offset_sunrise", 0), settings_.get_int("sun", "offset_sunset", 0)});
}

std::string Controller::schedule_mode() const {
    const std::string mode = settings_.get("schedule", "mode");
    if (!mode.empty()) return mode;
    return settings_.get_int("sun", "enabled", 0) ? "sun" : "off";  // written by earlier versions
}

// Applies what is due and arms one timer for the next change.
void Controller::run_schedule() {
    KillTimer(window_, kSunTimer);
    update_icon();  // day and night forms
    // Nothing changes under a game or a film. Looked at again a minute later, only then.
    const bool paused = settings_.get_int("general", "pause_fullscreen", 1) != 0 && full_screen_in_front();
    const std::int64_t wait = paused ? 60 : std::min(apply_brightness(), apply_appearance());
    SetCoalescableTimer(window_, kSunTimer, static_cast<UINT>(std::clamp<std::int64_t>(wait, 1, kMaxWaitSeconds) * 1000),
                        nullptr, 1000);
}

// Returns the seconds until the next level change.
std::int64_t Controller::apply_brightness() {
    const std::string mode = schedule_mode();
    std::int64_t since = 0, wait = kMaxWaitSeconds;
    std::string section, key, monitor_key;
    int fallback = 50;
    if (mode == "clock") {
        SYSTEMTIME local;
        GetLocalTime(&local);
        const auto state = clock_state(parse_times(settings_.get("clock", "times")),
                                       local.wHour * 3600 + local.wMinute * 60 + local.wSecond);
        if (!state) return kMaxWaitSeconds;
        since = unix_now() - state->since_seconds;
        wait = state->wait_seconds;
        section = "clock";
        monitor_key = "clock." + format_time(state->minute);
        key = "level." + format_time(state->minute);
    } else {
        const auto sun = current_sun();
        if (!sun) return kMaxWaitSeconds;
        // With the schedule off the timer still runs, for the day and night icon.
        if (sun->next) wait = *sun->next - unix_now() + 2;
        if (mode == "sun") {
            since = sun->since;
            section = "sun";
            key = monitor_key = period_key(sun->period);
            fallback = default_level(sun->period);
        }
    }
    const std::int64_t applied = std::strtoll(settings_.get("schedule", "applied", "0").c_str(), nullptr, 10);
    if (mode != "off" && !state_.monitors.empty() && preset_due(since, applied, locked_)) {
        apply_levels(section, key, monitor_key, fallback);
        settings_.set("schedule", "applied", std::to_string(since));
        save_settings(settings_);
    }
    return wait;
}

void Controller::apply_levels(const std::string& section, const std::string& key, const std::string& monitor_key, int fallback) {
    const int common = settings_.get_int(section, key, fallback);
    gate_.changed();
    for (auto& monitor : state_.monitors) {
        monitor.percent = std::clamp(settings_.get_int(monitor_section(monitor.id), monitor_key, common), 0, 100);
        write(monitor);
    }
    move_panel(std::clamp(common, 0, 100));
    update_icon();
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
}

// The WMI event is watched only while there is a panel to watch.
void Controller::watch_panel() {
    const bool panel = state_.panel.has_value();
    if (panel == watching_panel_) return;
    watching_panel_ = panel;
    monitors_.watch_panel(panel, kPanelEvent);
}

void Controller::on_panel_level(int percent) {
    if (locked_ || GetTickCount64() - panel_written_at_ < kEchoMs) return;
    gate_.changed();
    state_.panel = percent;
    for (auto& monitor : state_.monitors) {
        monitor.percent = percent;
        if (!monitor.internal) write(monitor);
    }
    update_icon();
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
}

// Windows shows its own consent window the first time; it needs our window in front.
void Controller::request_location() { ask_location_access(window_, kAccessMessage); }

void Controller::on_location_access(bool allowed) {
    if (!allowed) return on_location(nullptr);
    locating_ = std::jthread([window = window_] {
        const auto found = read_windows_location();
        auto result = found ? std::make_unique<Position>(*found) : nullptr;
        if (PostMessageW(window, kLocationMessage, 0, reinterpret_cast<LPARAM>(result.get()))) result.release();
    });
}

void Controller::on_location(std::unique_ptr<Position> found) {
    if (!found) {
        tray_.notify(tr("location_failed"));
        search_status_ = "location_failed";
        settings_window_.refresh();
        return;
    }
    settings_.set("sun", "latitude", std::to_string(found->latitude));
    settings_.set("sun", "longitude", std::to_string(found->longitude));
    settings_.set("sun", "place", "");
    save_settings(settings_);
    search_status_ = "location_saved";
    settings_window_.refresh();
    run_schedule();
}

bool Controller::handle_event(UINT message, WPARAM wparam, LPARAM lparam) {
    if (keys_ && keys_->handle(message, wparam, lparam)) return true;
    switch (message) {
    case WM_WTSSESSION_CHANGE:
        if (wparam == WTS_SESSION_LOCK) on_lock(true);
        if (wparam == WTS_SESSION_UNLOCK) on_lock(false);
        return true;
    case WM_TIMECHANGE:
        run_schedule();
        return false;
    case WM_POWERBROADCAST:
        if (wparam == PBT_APMRESUMEAUTOMATIC) run_schedule();
        return false;
    case WM_TIMER:
        if (wparam == kSunTimer) {
            run_schedule();
        } else if (wparam == kRepeatTimer) {
            on_wheel(held_direction_ * kKeyNotches * WHEEL_DELTA);
            if (++repeats_ >= kMaxRepeats) KillTimer(window_, kRepeatTimer);
            else SetTimer(window_, kRepeatTimer, kRepeatMs, nullptr);
        } else if (wparam == kSyncTimer) {
            KillTimer(window_, kSyncTimer);
            monitors_.read_panel(kPanelSync);
        } else {
            return false;
        }
        return true;
    case kPanelSync:
        panel_written_at_ = 0;
        [[fallthrough]];
    case kPanelEvent:
        on_panel_level(static_cast<int>(wparam));
        return true;
    case kSearchMessage:
        on_search(std::unique_ptr<SearchResult>(reinterpret_cast<SearchResult*>(lparam)));
        return true;
    case kAccessMessage:
        on_location_access(wparam != 0);
        return true;
    case kLocationMessage:
        on_location(std::unique_ptr<Position>(reinterpret_cast<Position*>(lparam)));
        return true;
    default:
        return false;
    }
}

}  // namespace monilux
