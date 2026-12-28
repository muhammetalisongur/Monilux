#pragma once

#include <windows.h>

#include <atomic>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/vcp.h"
#include "core/warmth.h"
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
    bool software = false;       // does not take its brightness from the computer: the picture is darkened
};

// What more one external monitor offers; only what it reports as supported.
struct MonitorDetails {
    std::wstring id;
    std::optional<int> contrast, volume;  // percent
    std::optional<bool> muted;
    std::wstring sound;       // its sound output in Windows, empty when it has none
    bool sound_here = false;  // the computer plays through it
    int sound_volume = 100;   // of that output in Windows
    std::optional<int> input;
    std::vector<std::uint8_t> inputs;
    std::string power;  // power_support()
    std::string capabilities;  // as the monitor wrote them, for diagnostics
    bool colours_read = false;   // asked for its colours; without `gains` it has none to change
    std::optional<Gains> gains;
    bool colours_missed = false;  // it has them but did not answer
    std::uint8_t reset = 0;  // factory_reset_code(), 0 when it has none
};

// What a monitor shows after it was given its factory values; percent of the hardware range.
struct FactoryResult {
    std::wstring id;
    bool accepted = false;
    std::optional<int> brightness, contrast, volume;
};

enum class OffTrial { woke, stuck, stayed_on };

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
    // Its colours take longer and are read only where they are needed.
    void read_details(UINT message, bool colours);
    // `back`: its own colours, with the preset they belong to. Posts `message`, unless it is 0, with a
    // std::wstring* (the id) in LPARAM and what became of it in WPARAM.
    enum class Colours { back, refused, lost };  // refused: some answer yes and change nothing; lost: not back yet
    void set_gains(const std::wstring& id, const Gains& gains, bool back, UINT message);
    void set_feature(const std::wstring& id, std::uint8_t code, int percent);  // contrast, volume
    void set_raw(const std::wstring& id, std::uint8_t code, std::uint32_t value);  // mute, input
    // Any code, as the user wrote it. Posts `message`, unless it is 0: WPARAM accepted, LPARAM the value read back or -1.
    void send_code(const std::wstring& id, std::uint8_t code, std::uint32_t value, UINT message);
    // The value that switches each one off; sleep for one that is not here.
    void set_off_values(const std::map<std::wstring, std::uint32_t>& values);
    // Fully off and on again after some seconds; posts `message` with a OffTrial in WPARAM.
    void try_off(const std::wstring& id, bool full, UINT message);
    // Posts `message` with a FactoryResult* in LPARAM once the monitor answers again.
    void factory_reset(const std::wstring& id, std::uint8_t code, UINT message);
    void displays_changed();
    void release_panel();
    void set_power(const std::vector<std::wstring>& ids, bool on, DWORD delay_ms);
    void toggle_power(const std::vector<std::wstring>& ids);
    // Those that say they are off are switched on; for the start, when the program ended while they were.
    void wake_sleeping(const std::vector<std::wstring>& ids);
    // A profile's choice; it does not replace a pending lock or unlock.
    void set_profile_power(const std::vector<std::wstring>& on, const std::vector<std::wstring>& off);
    // Panel changes and read_panel() post `message` with the level in WPARAM.
    void watch_panel(bool watch, UINT message);
    void flush();  // waits, briefly, until what is queued has been done
    void read_panel(UINT message);

    // The computer plays through this output from now on; read_details() tells whether it does.
    void play_through(const std::wstring& output);
    void set_output_volume(const std::wstring& output, int percent);  // in Windows
    // Posts `message` with a std::map<std::wstring, SoundOutput>* in LPARAM; asks no monitor.
    void read_sounds(UINT message);
    // Posts `message` with the input in WPARAM, 0 when it does not say, and a std::wstring* (the id) in LPARAM.
    void read_input(const std::wstring& id, UINT message);

private:
    void read_all();
    void add_unlisted(const std::wstring& id, Capabilities& known);
    void open_ddc();
    void write_power(const std::vector<std::wstring>& ids, bool on);
    void post_wake(std::uint32_t order, int attempt);

    HWND window_;
    UINT message_;
    std::atomic<std::uint32_t> power_order_ = 0;  // a newer order to switch on or off ends the waking before it
    // Worker thread only:
    Ddc ddc_;
    std::set<std::wstring> waking_;  // told to switch on, not yet seen to be on
    Panel panel_;
    std::map<std::wstring, std::uint32_t> maximum_;
    std::map<std::wstring, std::uint32_t> feature_maximum_;  // key: id + code
    std::map<std::wstring, Capabilities> capabilities_;
    std::set<std::wstring> warm_;  // seen to have taken warmer colours
    struct Warming {  // told to, not seen yet
        std::optional<VcpValue> green, blue;  // before
        Gains wanted;
        int tries = 0;
        ULONGLONG at = 0;
    };
    std::map<std::wstring, Warming> warming_;
    bool write_gains(const std::wstring& id, const Gains& gains);
    void check_gains(const std::wstring& id, UINT message);
    void tell_colours(const std::wstring& id, Colours outcome, UINT message);
    std::map<std::wstring, std::uint32_t> off_values_;
    bool open_ = false;
    bool com_ = false;
    unsigned profile_power_ = 0, codes_sent_ = 0;  // UI thread only
    // Last member: its thread stops before the state above goes away.
    Worker worker_;
};

}  // namespace monilux
