// What happens without a click: keys, lock and unlock, sun periods, panel changes, location.
#include "app/controller.h"

#include <wtsapi32.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "app/language.h"
#include "core/event_log.h"
#include "core/profiles.h"
#include "platform/light_sensor.h"
#include "platform/cleaning.h"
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
    sync_sound_share();
    keys_ = std::make_unique<Keys>(window_, KeyCallbacks{
        [this](int direction) { on_brightness_key(direction); },
        [this](int job) { on_key(job); },
        [this](unsigned modifiers, unsigned key) { settings_window_.captured_key(key, modifiers); },
    });
    apply_key_settings();
    WTSRegisterSessionNotification(window_, NOTIFY_FOR_THIS_SESSION);
    if (const auto until = std::strtoll(settings_.get("schedule", "hold_until", "0").c_str(), nullptr, 10); until > unix_now()) {
        paused_ = true;  // it was closed meanwhile
        paused_until_ = until;
        hold_choice_ = settings_.get_int("schedule", "hold", 1);
    }
    run_schedule();
    watch_room_light();
    on_power();
    update_awake();
    watch_attached();
}

void Controller::stop_events() {
    sound_share_.reset();
    if (awake_) keep_display_on(false);
    watch_display_power(false, window_);
    watch_light(false, window_, kLightMessage);
    WTSUnRegisterSessionNotification(window_);
    keys_.reset();
    end_idle();
    for (const UINT_PTR timer : {kSunTimer, kRepeatTimer, kSyncTimer, kIdleTimer, kScreenOffTimer, kProfileTimer, kBreakTimer, kLightTimer, kAwakeTimer, kFullScreenTimer, kWarmthTimer, kUpdatedTimer, kUndoTimer, kInputTimer}) KillTimer(window_, timer);
}

// With a panel in use Windows moves it itself and its events bring the others along.
void Controller::on_brightness_key(int direction) {
    if (cleaning()) direction = 0;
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
    move_by_key(direction);
    peek_flyout();
    SetTimer(window_, kRepeatTimer, kRepeatDelayMs, nullptr);
}

void Controller::step_levels(int change) {
    if (locked_) return;
    std::vector<std::wstring> touched;
    for (const auto& monitor : state_.monitors) touched.push_back(monitor.id);
    changed_by_hand(touched);
    cancel_ramp();
    gate_.changed();
    for (auto& monitor : state_.monitors) {
        step_monitor(monitor, change);
    }
    move_panel(linked_level());
    update_icon();
    flyout_.update(rows(), linked());
    settings_window_.refresh();
}

std::vector<std::wstring> Controller::power_targets() const {
    std::vector<std::wstring> ids;
    for (const auto& monitor : state_.monitors) {
        if (can_power(monitor) && settings_.get_int(monitor_section(monitor.id), "power", 0)) ids.push_back(monitor.id);
    }
    return ids;
}

std::vector<std::wstring> Controller::key_targets() const {
    std::vector<std::wstring> ids;
    for (const auto& monitor : state_.monitors) {
        if (can_power(monitor) && settings_.get_int(monitor_section(monitor.id), "key_off", 1)) ids.push_back(monitor.id);
    }
    return ids;
}

// Win+L cannot be changed; the lock is only noticed.
void Controller::on_lock(bool locked) {
    log_event(locked ? "locked" : "unlocked");
    stop_cleaning();
    end_idle();
    if (locked) {
        focus_after_unlock_ = focus_;
        set_focus_mode(false);
    }
    locked_ = locked;
    update_awake();
    cancel_ramp();
    on_brightness_key(0);
    if (locked) {
        if (const auto targets = power_targets(); !targets.empty()) switched_ = targets;
    }
    std::vector<std::wstring> targets = switched_;
    if (!locked) {  // a screen a profile switched off stays off
        std::erase_if(targets, [this](const std::wstring& id) {
            return std::find(profile_off_.begin(), profile_off_.end(), id) != profile_off_.end();
        });
    }
    if (!targets.empty()) monitors_.set_power(targets, !locked, locked ? 0 : kUnlockDelayMs);
    if (!locked) {
        arm_break();  // the time away was the break
        run_schedule();
        use_battery_profile();
        watch_attached();
        if (std::exchange(focus_after_unlock_, false)) set_focus_mode(true);
    }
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

// Applies what is due and arms one timer for the next change.
void Controller::run_schedule() {
    KillTimer(window_, kSunTimer);
    update_icon();  // day and night forms
    daily_update_check();
    // Nothing changes under a game or a film. Looked at again a minute later, only then.
    // What the user has just switched on in the settings is seen at once all the same.
    const bool paused = !schedule_at_once_ && settings_.get_int("general", "pause_fullscreen", 1) != 0 && full_screen_in_front();
    // A profile that is only for a while is not overwritten by the schedule meanwhile.
    const std::int64_t wait = paused || dimmed_ || held_ || focus_ || presenting_ ? 60 : std::min(apply_brightness(), apply_appearance());
    SetCoalescableTimer(window_, kSunTimer, static_cast<UINT>(std::clamp<std::int64_t>(wait, 1, kMaxWaitSeconds) * 1000),
                        nullptr, 1000);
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
    log_event("panel level " + std::to_string(percent));
    remember_levels();
    cancel_ramp();
    gate_.changed();
    state_.panel = percent;
    for (auto& monitor : state_.monitors) {
        monitor.percent = percent;
        if (!monitor.internal) write(monitor);
    }
    sync_shades();
    update_icon();
    flyout_.update(rows(), linked());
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
        update_notice_ = theme_notice_ = false;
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
    follow_sun(settings_);
    schedule_edited();
}

bool Controller::handle_event(UINT message, WPARAM wparam, LPARAM lparam) {
    if (dimmed_ && message == WM_INPUT) end_idle();  // the key or movement still counts below
    if (keys_ && keys_->handle(message, wparam, lparam)) return true;
    switch (message) {
    case WM_WTSSESSION_CHANGE:
        if (wparam == WTS_SESSION_LOCK) on_lock(true);
        if (wparam == WTS_SESSION_UNLOCK) on_lock(false);
        return true;
    case WM_TIMECHANGE:
        update_awake();
        run_schedule();
        return false;
    case WM_POWERBROADCAST:
        if (wparam == PBT_APMRESUMEAUTOMATIC) {
            log_event("resumed from sleep");
            run_schedule();
            update_awake();
        }
        if (wparam == PBT_POWERSETTINGCHANGE) on_display_power(lparam);
        if (wparam == PBT_APMRESUMEAUTOMATIC || wparam == PBT_APMPOWERSTATUSCHANGE) on_power();
        return false;
    case WM_TIMER:
        if (wparam == kIdleTimer) {
            on_idle_timer();
        } else if (wparam == kScreenOffTimer) {
            KillTimer(window_, kScreenOffTimer);
            turn_screens_off();
        } else if (wparam == kBreakTimer) {
            on_break_timer();
        } else if (wparam == kProfileTimer) {
            restore_held();
        } else if (wparam == kAwakeTimer) {
            update_awake();
        } else if (wparam == kAttachedTimer) {
            on_attached_timer();
        } else if (wparam == kFullScreenTimer) {
            on_full_screen_timer();
        } else if (wparam == kWarmthTimer) {
            end_preview();
            sync_warmth();
        } else if (wparam == kLightTimer) {
            apply_light();
        } else if (wparam == kRampTimer) {
            step_ramp();
        } else if (wparam == kInputTimer) {
            check_inputs();
        } else if (wparam == kUndoTimer) {
            forget_levels();
        } else if (wparam == kUpdatedTimer) {
            KillTimer(window_, kUpdatedTimer);
            if (update_status_ == "update_done") update_status_ = "update_none";
            settings_window_.refresh();
        } else if (wparam == kSunTimer) {
            run_schedule();
        } else if (wparam == kRepeatTimer) {
            move_by_key(held_direction_);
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
        // Our own writes come back too, at times late (behind a monitor waking up): a level we
        // already know is not news.
        if (message == kPanelEvent && state_.panel == static_cast<int>(wparam)) return true;
        on_panel_level(static_cast<int>(wparam));
        return true;
    case kLightMessage:
        on_light(static_cast<double>(wparam) / 10);
        return true;
    case kUpdateMessage:
        on_update(std::unique_ptr<std::string>(reinterpret_cast<std::string*>(lparam)));
        return true;
    case kStoreMessage:
        finish_update(wparam ? asked_ : "0");  // the Store has none yet: nothing to tell
        return true;
    case kInstallMessage:
        on_install(static_cast<int>(wparam));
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
