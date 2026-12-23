#pragma once

#include <windows.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/worker.h"
#include "platform/ddc.h"
#include "platform/panel.h"

namespace monilux {

struct MonitorState {
    std::wstring id;
    std::wstring label;
    int percent = 0;
    bool internal = false;
};

struct Snapshot {
    std::vector<MonitorState> monitors;  // left to right
    std::optional<int> panel;
};

// Every DDC/CI and WMI call runs on one background thread.
class MonitorService {
public:
    // A refresh posts `message` to `window`; LPARAM is a Snapshot* the receiver deletes.
    MonitorService(HWND window, UINT message);
    ~MonitorService();

    void refresh();
    void set_brightness(const std::wstring& id, bool internal, int percent);
    void displays_changed();
    void release_panel();
    void set_power(const std::vector<std::wstring>& ids, bool on, DWORD delay_ms);
    void toggle_power(const std::vector<std::wstring>& ids);
    // Panel changes and read_panel() post `message` with the level in WPARAM.
    void watch_panel(bool watch, UINT message);
    void read_panel(UINT message);

private:
    void read_all();
    void open_ddc();
    void write_power(const std::vector<std::wstring>& ids, bool on);

    HWND window_;
    UINT message_;
    // Worker thread only:
    Ddc ddc_;
    Panel panel_;
    std::map<std::wstring, std::uint32_t> maximum_;
    bool open_ = false;
    bool com_ = false;
    // Last member: its thread stops before the state above goes away.
    Worker worker_;
};

}  // namespace monilux
