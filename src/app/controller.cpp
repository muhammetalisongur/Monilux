#include "app/controller.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>

#include "app/tray_wheel.h"
#include "core/flyout_layout.h"
#include "platform/system.h"
#include "../../res/resource.h"

namespace monilux {
namespace {

constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kSnapshotMessage = WM_APP + 2;
constexpr UINT kWheelMessage = WM_APP + 3;
constexpr UINT kCommandOpen = 1;
constexpr UINT kCommandExit = 2;
constexpr int kWheelStep = 5;
constexpr ULONGLONG kFreshMs = 3000;

}  // namespace

Controller::Controller(HINSTANCE instance, HWND window)
    : instance_(instance),
      window_(window),
      settings_(load_settings()),
      linked_(settings_.get_int("flyout", "linked", 0) != 0),
      monitors_(window, kSnapshotMessage),
      flyout_({
          [this](int row, int percent) { level_from_user(row, percent); },
          [this] {
              linked_ = !linked_;
              settings_.set("flyout", "linked", linked_ ? "1" : "0");
              save_settings(settings_);
              flyout_.update(rows(), linked_);
          },
          [this] {
              flyout_.set_busy(true);
              refresh();
          },
          [this] {
              flyout_closed_at_ = GetTickCount64();
              monitors_.release_panel();
          },
      }) {
    update_icon();
    // At sign-in the taskbar may not exist yet; TaskbarCreated adds the icon then.
    tray_.add(window_, kTrayMessage, icon_);
    // Read once at start, so the first open already shows the real values.
    refresh();
}

Controller::~Controller() {
    TrayWheel::stop();
    flyout_.close();
    tray_.remove();
    if (icon_) DestroyIcon(icon_);
}

void Controller::update_icon() {
    // Before the first reading the knob sits in the middle. Night forms follow with the sun times.
    const int level = state_.monitors.empty() ? 50 : linked_level();
    const int resource = IDI_TRAY_FIRST + tray_icon_index(false, taskbar_is_light(), level);
    if (resource == icon_id_) return;
    HICON icon = nullptr;
    if (FAILED(LoadIconMetric(instance_, MAKEINTRESOURCEW(resource), LIM_SMALL, &icon))) return;
    tray_.set_icon(icon);
    if (icon_) DestroyIcon(icon_);
    icon_ = icon;
    icon_id_ = resource;
}

int Controller::linked_level() const {
    if (state_.panel) return *state_.panel;
    if (state_.monitors.empty()) return 0;
    int sum = 0;
    for (const auto& monitor : state_.monitors) sum += monitor.percent;
    return sum / static_cast<int>(state_.monitors.size());
}

std::vector<FlyoutRow> Controller::rows() const {
    if (linked_ && !state_.monitors.empty()) return {{L"All monitors", linked_level()}};
    std::vector<FlyoutRow> result;
    for (const auto& monitor : state_.monitors) result.push_back({monitor.label, monitor.percent});
    return result;
}

void Controller::refresh() {
    if (gate_.request()) monitors_.refresh();
}

void Controller::level_from_user(int row, int percent) {
    gate_.changed();
    if (linked_) {
        set_all(percent);
    } else if (row < static_cast<int>(state_.monitors.size())) {
        MonitorState& monitor = state_.monitors[row];
        monitor.percent = percent;
        if (monitor.internal) state_.panel = percent;
        monitors_.set_brightness(monitor.id, monitor.internal, percent);
        update_icon();
    }
}

void Controller::set_all(int percent) {
    gate_.changed();
    for (auto& monitor : state_.monitors) {
        monitor.percent = percent;
        monitors_.set_brightness(monitor.id, monitor.internal, percent);
    }
    if (state_.panel) state_.panel = percent;
    update_icon();
}

void Controller::open_flyout() {
    // The click that just closed it must not open it again.
    if (GetTickCount64() - flyout_closed_at_ < 300) return;
    RECT icon{};
    POINT anchor;
    if (tray_.bounds(icon)) {
        anchor = {(icon.left + icon.right) / 2, icon.top};
    } else {
        GetCursorPos(&anchor);
    }
    flyout_.show(rows(), linked_, anchor);  // the last known values at once
    refresh();                              // then the real ones
}

void Controller::on_snapshot(std::unique_ptr<Snapshot> snapshot) {
    if (!gate_.accept()) {
        refresh();  // something changed while this one was being read
        return;
    }
    state_ = std::move(*snapshot);
    synced_at_ = GetTickCount64();
    update_icon();
    flyout_.update(rows(), linked_);
    flyout_.set_busy(false);
    if (wheel_delta_) apply_wheel();
}

void Controller::on_wheel(int delta) {
    wheel_delta_ += delta;
    if (!gate_.pending() && synced_at_ && GetTickCount64() - synced_at_ < kFreshMs) {
        apply_wheel();
    } else {
        refresh();  // applied when the values arrive
    }
}

void Controller::apply_wheel() {
    const int notches = wheel_delta_ / WHEEL_DELTA;
    wheel_delta_ -= notches * WHEEL_DELTA;
    if (!notches || state_.monitors.empty()) return;
    const int level = std::clamp(linked_level() + notches * kWheelStep, 0, 100);
    set_all(level);
    synced_at_ = GetTickCount64();
    tray_.set_tip(L"Monilux - " + std::to_wstring(level) + L"%");
    flyout_.update(rows(), linked_);
}

void Controller::show_menu(POINT at) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, kCommandOpen, L"Brightness");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCommandExit, L"Exit");
    SetMenuDefaultItem(menu, kCommandOpen, FALSE);
    // Without this the menu would not close on an outside click.
    SetForegroundWindow(window_);
    TrackPopupMenuEx(menu, TPM_RIGHTBUTTON, at.x, at.y, window_, nullptr);
    PostMessageW(window_, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

void Controller::on_tray(WPARAM wparam, LPARAM lparam) {
    switch (LOWORD(lparam)) {
    case NIN_SELECT:
    case NIN_KEYSELECT:
        open_flyout();
        break;
    case WM_CONTEXTMENU:
        show_menu({GET_X_LPARAM(wparam), GET_Y_LPARAM(wparam)});
        break;
    case WM_MOUSEMOVE: {
        RECT icon{};
        POINT pointer{};
        if (tray_.bounds(icon) && GetCursorPos(&pointer) && PtInRect(&icon, pointer)) {
            TrayWheel::watch(window_, kWheelMessage, icon);
        }
        break;
    }
    }
}

bool Controller::handle(UINT message, WPARAM wparam, LPARAM lparam) {
    static const UINT taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    if (message == taskbar_created) {
        tray_.add(window_, kTrayMessage, icon_);
        return true;
    }
    switch (message) {
    case kTrayMessage:
        on_tray(wparam, lparam);
        return true;
    case kSnapshotMessage:
        on_snapshot(std::unique_ptr<Snapshot>(reinterpret_cast<Snapshot*>(lparam)));
        return true;
    case kWheelMessage:
        on_wheel(static_cast<short>(wparam));
        return true;
    case WM_COMMAND:
        if (LOWORD(wparam) == kCommandOpen) open_flyout();
        if (LOWORD(wparam) == kCommandExit) DestroyWindow(window_);
        return true;
    case WM_DISPLAYCHANGE:
        monitors_.displays_changed();
        gate_.changed();
        synced_at_ = 0;
        refresh();
        return false;
    case WM_SETTINGCHANGE:
        if (lparam && lstrcmpW(reinterpret_cast<const wchar_t*>(lparam), L"ImmersiveColorSet") == 0) update_icon();
        return false;
    default:
        return false;
    }
}

}  // namespace monilux
