#pragma once

#include <windows.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/vcp.h"
#include "core/worker.h"
#include "platform/ddc.h"
#include "platform/panel.h"

namespace monilux {

struct MonitorState {
    std::wstring id;
    std::wstring label;
    int percent = 0;
    bool internal = false;
    std::wstring default_label;  // label before the user's own name
    bool hidden = false;         // not shown in the flyout
};

// What more one external monitor offers; only what it reports as supported.
struct MonitorDetails {
    std::wstring id;
    std::optional<int> contrast, volume;  // percent
    std::optional<bool> muted;
    std::optional<int> input;
    std::vector<std::uint8_t> inputs;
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
    // Posts `message` with a std::vector<MonitorDetails>* in LPARAM.
    void read_details(UINT message);
    void set_feature(const std::wstring& id, std::uint8_t code, int percent);  // contrast, volume
    void set_raw(const std::wstring& id, std::uint8_t code, std::uint32_t value);  // mute, input
    void displays_changed();
    void release_panel();
    void set_power(const std::vector<std::wstring>& ids, bool on, DWORD delay_ms);
    void toggle_power(const std::vector<std::wstring>& ids);
    // A profile's choice; it does not replace a pending lock or unlock.
    void set_profile_power(const std::vector<std::wstring>& on, const std::vector<std::wstring>& off);
    // Panel changes and read_panel() post `message` with the level in WPARAM.
    void watch_panel(bool watch, UINT message);
    void flush();  // waits, briefly, until what is queued has been done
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
    std::map<std::wstring, std::uint32_t> feature_maximum_;  // key: id + code
    std::map<std::wstring, Capabilities> capabilities_;
    bool open_ = false;
    bool com_ = false;
    unsigned profile_power_ = 0;  // UI thread only
    // Last member: its thread stops before the state above goes away.
    Worker worker_;
};

}  // namespace monilux
