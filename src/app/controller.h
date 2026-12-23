#pragma once

#include <windows.h>

#include <memory>

#include "app/monitor_service.h"
#include "app/tray.h"
#include "app/tray_icons.h"
#include "core/refresh_gate.h"
#include "core/settings.h"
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
    MonitorService monitors_;
    Flyout flyout_;
};

}  // namespace monilux
