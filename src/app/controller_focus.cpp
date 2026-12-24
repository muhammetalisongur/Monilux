// Comfort: focus mode, which keeps only the screen in use bright, and the break reminder.
#include "app/controller.h"

#include <algorithm>

#include "app/language.h"
#include "platform/displays.h"
#include "platform/programs.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr std::uint64_t kRestedMs = 5 * 60'000;  // away that long counts as a break

// The monitor id behind the screen a window is mostly on.
std::wstring monitor_of(HWND window) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &info)) return {};
    for (const Display& display : active_displays()) {
        if (display.gdi_device == info.szDevice) return display.id;
    }
    return {};
}

}  // namespace

void Controller::set_focus_mode(bool on) {
    if (on == focus_ || locked_) return;
    focus_ = on;
    watch_programs();
    if (on) {
        active_profile_ = 0;
        cancel_ramp();
        focus_on(monitor_of(GetForegroundWindow()));
    } else {
        focus_on({});
        focused_.clear();
        run_schedule();  // a change that fell due meanwhile
    }
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
}

void Controller::follow_focus(HWND window) {
    // The desktop and the taskbar are not where the work is.
    wchar_t name[32]{};
    GetClassNameW(window, name, 32);
    for (const wchar_t* shell : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"Progman", L"WorkerW"}) {
        if (lstrcmpW(name, shell) == 0) return;
    }
    const std::wstring id = monitor_of(window);
    if (!id.empty() && id != focused_) focus_on(id);
}

// Every other screen goes down to the focus level; an empty id brings all of them back.
void Controller::focus_on(const std::wstring& id) {
    const int low = std::clamp(settings_.get_int("focus", "level", 20), 0, 100);
    gate_.changed();
    focused_ = id;
    for (MonitorState& monitor : state_.monitors) {
        const auto kept = std::find_if(before_focus_.begin(), before_focus_.end(),
                                       [&](const auto& entry) { return entry.first == monitor.id; });
        if (id.empty() || monitor.id == id) {
            if (kept == before_focus_.end()) continue;
            monitor.percent = kept->second;
            before_focus_.erase(kept);
            write(monitor);
        } else if (kept == before_focus_.end() && monitor.percent > low) {
            before_focus_.emplace_back(monitor.id, monitor.percent);
            monitor.percent = low;
            write(monitor);
        }
    }
    update_icon();
}

// One timer for the whole stretch of work: nothing is measured in between.
void Controller::arm_break() {
    KillTimer(window_, kBreakTimer);
    if (!settings_.get_int("break", "enabled", 0)) return;
    const int minutes = std::clamp(settings_.get_int("break", "minutes", 20), 1, 240);
    SetCoalescableTimer(window_, kBreakTimer, minutes * 60'000u, nullptr, 5000);
}

void Controller::on_break_timer() {
    // Somebody who has been away has had their break; a full screen is not interrupted.
    if (!locked_ && idle_milliseconds() < kRestedMs && !full_screen_in_front()) tray_.notify(tr("break_text"));
    arm_break();
}

void Controller::comfort_rows(std::vector<Item>& items) {
    Item heading;
    heading.id = L"h.comfort";
    heading.kind = Item::Kind::heading;
    heading.label = tr("comfort");
    items.push_back(heading);

    Item focus;
    focus.id = L"focus.on";
    focus.kind = Item::Kind::toggle;
    focus.icon = L'\uE7B3';
    focus.label = tr("focus_mode");
    focus.detail = tr("focus_detail");
    focus.on = focus_;
    focus.toggled = [this](bool on) { set_focus_mode(on); };
    items.push_back(focus);

    if (focus.on) {
        Item level;
        level.id = L"focus.level";
        level.kind = Item::Kind::slider;
        level.joined = true;
        level.label = tr("focus_level");
        level.level = settings_.get_int("focus", "level", 20);
        level.changed = [this](int value) { store("focus", "level", std::to_string(value)); };
        items.push_back(level);
    }

    Item reminder = toggle(L"break.enabled", "break_reminder", "break", "enabled", false, [this] { arm_break(); });
    reminder.detail = tr("break_detail");
    reminder.icon = L'\uEC32';
    items.push_back(reminder);
    if (!reminder.on) return;
    Item minutes;
    minutes.id = L"break.minutes";
    minutes.kind = Item::Kind::field;
    minutes.joined = true;
    minutes.label = tr("idle_minutes");
    minutes.field_kind = FieldKind::number;
    minutes.value = std::to_wstring(settings_.get_int("break", "minutes", 20));
    minutes.submitted = [this, shown = minutes.value](const std::wstring& text) {
        if (text == shown) return;
        store("break", "minutes", std::to_string(std::clamp(std::wcstol(text.c_str(), nullptr, 10), 1L, 240L)));
        arm_break();
        settings_window_.refresh();
    };
    items.push_back(minutes);
}

}  // namespace monilux
