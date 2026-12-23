#include "app/controller.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>

#include "app/tray_wheel.h"
#include "core/flyout_layout.h"
#include "platform/system.h"
#include "../../res/resource.h"

namespace monilux {

std::string monitor_section(const std::wstring& id);  // controller_events.cpp

namespace {

constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kSnapshotMessage = WM_APP + 2;
constexpr UINT kWheelMessage = WM_APP + 3;
constexpr UINT kCommandOpen = 1;
constexpr UINT kCommandExit = 2;
constexpr UINT kCommandStyle = 10;  // + TrayStyle
constexpr UINT kCommandKnob = 20;
constexpr UINT kCommandAnimate = 21;
constexpr UINT kCommandSun = 30;
constexpr UINT kCommandLocation = 31;
constexpr UINT kCommandPower = 100;  // + monitor index
constexpr UINT_PTR kIconTimer = 1;
constexpr UINT kIconFrameMs = 35;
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
    start_events();
}

Controller::~Controller() {
    stop_events();
    TrayWheel::stop();
    flyout_.close();
    tray_.remove();
    if (icon_) DestroyIcon(icon_);
}

void Controller::show_icon(const TrayLook& look) {
    const HICON icon = make_tray_icon(instance_, look);
    if (!icon) return;
    tray_.set_icon(icon);
    if (icon_) DestroyIcon(icon_);
    icon_ = icon;
    look_ = look;
}

void Controller::update_icon() {
    TrayLook look = look_;
    look.style = parse_tray_style(settings_.get("tray", "style"));
    look.light_taskbar = taskbar_is_light();
    const auto sun = current_sun();
    look.night = sun && sun->dark();
    look.scale = 100;

    const int level = state_.monitors.empty() ? -1 : linked_level();
    const bool follows = settings_.get_int("tray", "knob", 1) != 0;
    target_step_ = follows && level >= 0 ? (level + 5) / 10 : 5;

    BOOL motion = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &motion, 0);
    const bool changed = shown_level_ >= 0 && level >= 0 && level != shown_level_;
    const bool animate = motion && changed && settings_.get_int("tray", "animate", 0) != 0;
    shown_level_ = level;

    if (animate && look.style == TrayStyle::monilux) {
        if (target_step_ != look_.step) SetTimer(window_, kIconTimer, kIconFrameMs, nullptr);
    } else if (animate) {
        pulse_frame_ = 0;
        SetTimer(window_, kIconTimer, kIconFrameMs, nullptr);
    } else {
        look.step = target_step_;
    }
    if (!icon_ || !(look == look_)) show_icon(look);
}

// Runs only while the icon is moving.
void Controller::animate_icon() {
    TrayLook look = look_;
    bool done;
    if (look.style == TrayStyle::monilux) {
        look.step = approach(look.step, target_step_);
        done = look.step == target_step_;
    } else {
        look.scale = pulse_scale(pulse_frame_++);
        done = pulse_frame_ >= kPulseFrames;
    }
    if (!(look == look_)) show_icon(look);
    if (done) KillTimer(window_, kIconTimer);
}

void Controller::set_tray_option(UINT command) {
    if (command == kCommandKnob) {
        settings_.set("tray", "knob", settings_.get_int("tray", "knob", 1) ? "0" : "1");
    } else if (command == kCommandAnimate) {
        settings_.set("tray", "animate", settings_.get_int("tray", "animate", 0) ? "0" : "1");
    } else {
        settings_.set("tray", "style", to_string(static_cast<TrayStyle>(command - kCommandStyle)));
    }
    save_settings(settings_);
    KillTimer(window_, kIconTimer);
    update_icon();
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
        if (monitor.internal) {
            state_.panel = percent;
            panel_written_at_ = GetTickCount64();
        }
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
    if (state_.panel) {
        state_.panel = percent;
        panel_written_at_ = GetTickCount64();
    }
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
    watch_panel();
    run_schedule();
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
    step_levels(notches);
}

void Controller::show_menu(POINT at) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, kCommandOpen, L"Brightness");
    if (HMENU icons = CreatePopupMenu()) {
        const auto style = parse_tray_style(settings_.get("tray", "style"));
        AppendMenuW(icons, MF_STRING, kCommandStyle + static_cast<UINT>(TrayStyle::monilux), L"Monilux");
        AppendMenuW(icons, MF_STRING, kCommandStyle + static_cast<UINT>(TrayStyle::sun), L"Windows sun");
        AppendMenuW(icons, MF_STRING, kCommandStyle + static_cast<UINT>(TrayStyle::monitor), L"Windows monitor");
        CheckMenuRadioItem(icons, kCommandStyle, kCommandStyle + 2, kCommandStyle + static_cast<UINT>(style), MF_BYCOMMAND);
        AppendMenuW(icons, MF_SEPARATOR, 0, nullptr);
        const UINT knob = (settings_.get_int("tray", "knob", 1) ? MF_CHECKED : MF_UNCHECKED) |
                          (style == TrayStyle::monilux ? MF_ENABLED : MF_GRAYED);
        AppendMenuW(icons, MF_STRING | knob, kCommandKnob, L"Knob follows brightness");
        AppendMenuW(icons, MF_STRING | (settings_.get_int("tray", "animate", 0) ? MF_CHECKED : MF_UNCHECKED),
                    kCommandAnimate, L"Animate on change");
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(icons), L"Tray icon");  // destroyed with the menu
    }
    add_menu_items(menu);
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

void Controller::add_menu_items(HMENU menu) {
    if (HMENU lock = CreatePopupMenu()) {
        for (std::size_t i = 0; i < state_.monitors.size(); ++i) {
            const MonitorState& monitor = state_.monitors[i];
            if (monitor.internal) continue;
            const bool on = settings_.get_int(monitor_section(monitor.id), "power", 0) != 0;
            AppendMenuW(lock, MF_STRING | (on ? MF_CHECKED : MF_UNCHECKED), kCommandPower + i, monitor.label.c_str());
        }
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(lock), L"Turn off on lock");
    }
    const UINT sun = (settings_.get_int("sun", "enabled", 0) ? MF_CHECKED : MF_UNCHECKED) |
                     (position() ? MF_ENABLED : MF_GRAYED);
    AppendMenuW(menu, MF_STRING | sun, kCommandSun, L"Brightness by sun");
    AppendMenuW(menu, MF_STRING, kCommandLocation, L"Use Windows location");
}

void Controller::run_command(UINT command) {
    if (command == kCommandSun) {
        const bool enable = !settings_.get_int("sun", "enabled", 0);
        settings_.set("sun", "enabled", enable ? "1" : "0");
        settings_.set("sun", "applied", "0");  // apply the current period at once
        save_settings(settings_);
        run_schedule();
    } else if (command == kCommandLocation) {
        request_location();
    } else if (command >= kCommandPower && command - kCommandPower < state_.monitors.size()) {
        const std::string section = monitor_section(state_.monitors[command - kCommandPower].id);
        settings_.set(section, "power", settings_.get_int(section, "power", 0) ? "0" : "1");
        save_settings(settings_);
    }
}

bool Controller::handle(UINT message, WPARAM wparam, LPARAM lparam) {
    if (handle_event(message, wparam, lparam)) return true;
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
        if (LOWORD(wparam) >= kCommandStyle && LOWORD(wparam) <= kCommandAnimate) set_tray_option(LOWORD(wparam));
        run_command(LOWORD(wparam));
        return true;
    case WM_TIMER:
        if (wparam != kIconTimer) return false;
        animate_icon();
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
