#pragma once

#include <windows.h>

#include <memory>
#include <thread>

#include "app/keys.h"
#include "app/monitor_service.h"
#include "app/tray.h"
#include "app/tray_icons.h"
#include "core/refresh_gate.h"
#include "core/settings.h"
#include "core/sun.h"
#include "platform/location.h"
#include "ui/flyout.h"

namespace monilux {

// Owns the tray icon, the flyout and the last known monitor state. UI thread only.
class Controller {
public:
    Controller(HINSTANCE instance, HWND window);
    ~Controller();

    // false when the message is not one of the controller's.
    bool handle(UINT message, WPARAM wparam, LPARAM lparam);

private:
    std::vector<FlyoutRow> rows() const;
    int linked_level() const;
    void level_from_user(int row, int percent);
    void set_all(int percent);
    void open_flyout();
    void refresh();
    void on_snapshot(std::unique_ptr<Snapshot> snapshot);
    void on_wheel(int delta);
    void apply_wheel();
    void on_tray(WPARAM wparam, LPARAM lparam);
    void update_icon();
    void show_icon(const TrayLook& look);
    void animate_icon();
    void set_tray_option(UINT command);
    void show_menu(POINT at);
    void add_menu_items(HMENU menu);
    void run_command(UINT command);

    // controller_events.cpp: keys, lock, sun and location
    void start_events();
    void stop_events();
    bool handle_event(UINT message, WPARAM wparam, LPARAM lparam);
    void apply_key_settings();
    void on_brightness_key(int direction);
    void step_levels(int notches);
    std::vector<std::wstring> power_targets() const;
    void on_lock(bool locked);
    std::optional<Position> position() const;
    std::optional<SunState> current_sun() const;
    void run_schedule();
    void apply_preset(const SunState& sun);
    void on_panel_level(int percent);
    void watch_panel();
    void request_location();
    void on_location(std::unique_ptr<Position> found);

    HINSTANCE instance_;
    HWND window_;
    Settings settings_;
    bool linked_ = false;
    Snapshot state_;
    RefreshGate gate_;
    ULONGLONG synced_at_ = 0;  // when state_ was last known to be true
    int wheel_delta_ = 0;
    ULONGLONG flyout_closed_at_ = 0;
    HICON icon_ = nullptr;
    TrayLook look_;              // what the tray shows now
    int target_step_ = 5;
    int shown_level_ = -1;       // level behind the icon, -1 before the first reading
    int pulse_frame_ = 0;
    Tray tray_;
    bool locked_ = false;
    // A monitor that is off can drop out of the list: remember what was switched.
    std::vector<std::wstring> switched_;
    bool watching_panel_ = false;
    ULONGLONG panel_written_at_ = 0;  // our own panel writes come back as events
    int held_direction_ = 0;
    int repeats_ = 0;
    std::unique_ptr<Keys> keys_;
    std::jthread locating_;
    MonitorService monitors_;
    Flyout flyout_;
};

}  // namespace monilux
