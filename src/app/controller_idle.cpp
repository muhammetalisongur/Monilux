// Dimming while nobody is at the computer. A single timer waits for the earliest moment the
// limit can be reached; input is watched only while the screens are dimmed. Later still they
// can be turned off as well: each by itself, because Windows puts many computers to sleep when it
// turns all screens off.
#include "app/controller.h"

#include <algorithm>
#include <utility>

#include "app/language.h"
#include "core/awake.h"
#include "core/event_log.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr UINT kLookAgainMs = 60'000;  // while something keeps the screen in use

bool watch_input(HWND window, bool on) {
    const DWORD flags = on ? RIDEV_INPUTSINK : RIDEV_REMOVE;
    const HWND target = on ? window : nullptr;
    const RAWINPUTDEVICE devices[] = {{0x01, 0x02, flags, target}, {0x01, 0x06, flags, target}};  // mouse, keyboard
    return RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE)) != FALSE;
}

}  // namespace

// Until the next stage: the dimming, then turning off.
std::uint64_t Controller::idle_limit() const {
    return (dimmed_ ? idle_off_minutes(settings_) : std::clamp(settings_.get_int("idle", "minutes", 5), 1, 240)) * 60'000ull;
}

void Controller::arm_idle() {
    KillTimer(window_, kIdleTimer);
    if (!idle_off_.empty() || !settings_.get_int("idle", "enabled", 0) || (dimmed_ && !settings_.get_int("idle", "off", 0))) return;
    const std::uint64_t limit = idle_limit();
    const std::uint64_t idle = idle_milliseconds();
    const std::uint64_t wait = idle < limit ? limit - idle : kLookAgainMs;
    SetCoalescableTimer(window_, kIdleTimer, static_cast<UINT>(std::max<std::uint64_t>(wait, 1000)), nullptr, 1000);
}

void Controller::on_idle_timer() {
    if (idle_milliseconds() < idle_limit() || locked_ || full_screen_in_front() || display_in_use() || state_.monitors.empty()) {
        arm_idle();
        return;
    }
    KillTimer(window_, kIdleTimer);
    if (dimmed_) {
        cancel_ramp();
        for (const MonitorState& monitor : state_.monitors) {
            const bool off = std::find(profile_off_.begin(), profile_off_.end(), monitor.id) != profile_off_.end();
            if (!off && can_power(monitor)) idle_off_.push_back(monitor.id);
        }
        log_event("idle: " + std::to_string(idle_off_.size()) + " monitors off");
        if (!idle_off_.empty()) monitors_.set_profile_power({}, idle_off_);
        return;
    }
    if (!watch_input(window_, true)) return;  // without it there would be no way back
    dimmed_ = true;
    cancel_ramp();
    gate_.changed();
    const int low = std::clamp(settings_.get_int("idle", "level", 10), 0, 100);
    log_event("idle: dimmed");
    const bool smooth = settings_.get_int("idle", "smooth", 1) != 0;
    before_idle_.clear();
    for (MonitorState& monitor : state_.monitors) {
        if (monitor.percent <= low) continue;
        before_idle_.emplace_back(monitor.id, monitor.percent);
        if (smooth) {
            ramp_.push_back({monitor.id, monitor.percent, low});
            continue;
        }
        monitor.percent = low;
        write(monitor);
    }
    if (!ramp_.empty()) {
        ramp_step_ = 0;
        ramp_common_ = -1;
        SetTimer(window_, kRampTimer, kRampStepMs, nullptr);
    }
    arm_idle();
    update_icon();
    flyout_.update(rows(), linked_);
}

void Controller::restore_idle() {
    gate_.changed();
    std::erase_if(before_idle_, [this](const auto& kept) {
        for (MonitorState& monitor : state_.monitors) {
            if (monitor.id != kept.first) continue;
            monitor.percent = kept.second;
            write(monitor);
            return true;
        }
        return false;  // not back in the list yet
    });
}

void Controller::end_idle() {
    if (!dimmed_) return;
    dimmed_ = false;
    // The levels wait in the queue behind it until the monitors are awake.
    if (!idle_off_.empty()) monitors_.set_profile_power(std::exchange(idle_off_, {}), {});
    log_event("idle: in use again");
    watch_input(window_, false);
    cancel_ramp();
    restore_idle();
    update_icon();
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
    run_schedule();  // a change that fell due meanwhile
    arm_idle();
}

void Controller::idle_rows(std::vector<Item>& items) {
    const auto again = [this] { arm_idle(); };
    Item enabled = toggle(L"idle.enabled", "idle_dim", "idle", "enabled", false, again);
    enabled.detail = tr("idle_detail");
    enabled.icon = L'\uE916';
    items.push_back(enabled);
    if (!enabled.on) return;

    Item minutes;
    minutes.kind = Item::Kind::field;
    minutes.id = L"idle.minutes";
    minutes.joined = true;
    minutes.label = tr("idle_minutes");
    minutes.field_kind = FieldKind::number;
    minutes.value = std::to_wstring(settings_.get_int("idle", "minutes", 5));
    minutes.submitted = [this, again, shown = minutes.value](const std::wstring& text) {
        if (text == shown) return;
        const long value = std::wcstol(text.c_str(), nullptr, 10);
        store("idle", "minutes", std::to_string(std::clamp(value, 1L, 240L)));
        again();
        settings_window_.refresh();
    };
    items.push_back(minutes);

    Item level;
    level.kind = Item::Kind::slider;
    level.id = L"idle.level";
    level.joined = true;
    level.label = tr("idle_level");
    level.level = settings_.get_int("idle", "level", 10);
    level.changed = [this](int value) { store("idle", "level", std::to_string(value)); };
    items.push_back(level);

    Item smooth = toggle(L"idle.smooth", "idle_smooth", "idle", "smooth", true);
    smooth.joined = true;
    items.push_back(smooth);

    const auto can = [this](const MonitorState& monitor) { return can_power(monitor); };
    if (std::none_of(state_.monitors.begin(), state_.monitors.end(), can)) return;
    Item off = toggle(L"idle.off", "idle_off", "idle", "off", false, again);
    off.detail = tr("idle_off_detail");
    off.joined = true;
    items.push_back(off);
    if (!off.on) return;
    Item later = minutes;
    later.id = L"idle.off_minutes";
    later.value = std::to_wstring(idle_off_minutes(settings_));
    later.submitted = [this, again, shown = later.value](const std::wstring& text) {
        if (text == shown) return;
        store("idle", "off_minutes", std::to_string(std::clamp(std::wcstol(text.c_str(), nullptr, 10), 1L, 480L)));
        again();
        settings_window_.refresh();
    };
    items.push_back(later);
}

}  // namespace monilux
