// Dimming while nobody is at the computer. A single timer waits for the earliest moment the
// limit can be reached; input is watched only while the screens are dimmed.
#include "app/controller.h"

#include <algorithm>

#include "app/language.h"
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

void Controller::arm_idle() {
    KillTimer(window_, kIdleTimer);
    if (dimmed_ || !settings_.get_int("idle", "enabled", 0)) return;
    const std::uint64_t limit = std::clamp(settings_.get_int("idle", "minutes", 5), 1, 240) * 60'000ull;
    const std::uint64_t idle = idle_milliseconds();
    const std::uint64_t wait = idle < limit ? limit - idle : kLookAgainMs;
    SetCoalescableTimer(window_, kIdleTimer, static_cast<UINT>(std::max<std::uint64_t>(wait, 1000)), nullptr, 1000);
}

void Controller::on_idle_timer() {
    const std::uint64_t limit = std::clamp(settings_.get_int("idle", "minutes", 5), 1, 240) * 60'000ull;
    if (idle_milliseconds() < limit || locked_ || full_screen_in_front() || display_in_use() || state_.monitors.empty()) {
        arm_idle();
        return;
    }
    KillTimer(window_, kIdleTimer);
    if (!watch_input(window_, true)) return;  // without it there would be no way back
    dimmed_ = true;
    cancel_ramp();
    gate_.changed();
    const int low = std::clamp(settings_.get_int("idle", "level", 10), 0, 100);
    before_idle_.clear();
    for (MonitorState& monitor : state_.monitors) {
        if (monitor.percent <= low) continue;
        before_idle_.emplace_back(monitor.id, monitor.percent);
        monitor.percent = low;
        write(monitor);
    }
    update_icon();
    flyout_.update(rows(), linked_);
}

void Controller::end_idle() {
    if (!dimmed_) return;
    dimmed_ = false;
    watch_input(window_, false);
    gate_.changed();
    for (const auto& [id, percent] : before_idle_) {
        for (MonitorState& monitor : state_.monitors) {
            if (monitor.id != id) continue;
            monitor.percent = percent;
            write(monitor);
        }
    }
    before_idle_.clear();
    update_icon();
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
    run_schedule();  // a change that fell due meanwhile
    arm_idle();
}

void Controller::idle_rows(std::vector<Item>& items) {
    const auto again = [this] { arm_idle(); };
    Item heading;
    heading.id = L"h.idle";
    heading.kind = Item::Kind::heading;
    heading.label = tr("idle");
    items.push_back(heading);

    Item enabled = toggle(L"idle.enabled", "idle_dim", "idle", "enabled", false, again);
    enabled.detail = tr("idle_detail");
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
}

}  // namespace monilux
