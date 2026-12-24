#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <vector>

#include "core/key_binding.h"

namespace monilux {

struct KeyCallbacks {
    std::function<void(int direction)> brightness;  // +1 / -1 while a brightness key is down, 0 released
    std::function<void(int direction)> assigned;    // +1 brighter, -1 darker
    std::function<void()> toggle_power;
    std::function<void(int index)> profile;
    std::function<void()> focus;
    std::function<void(unsigned modifiers, unsigned key)> captured;  // while capture(true)
};

// Brightness keys through raw input; assigned keys as hot keys. A keyboard or mouse hook
// exists only for an assignment that Windows cannot register as a hot key, and while a key is
// being chosen. Devices' own channels are read only while choosing or when one is assigned.
class Keys {
public:
    Keys(HWND window, KeyCallbacks callbacks) : window_(window), callbacks_(std::move(callbacks)) {}
    Keys(const Keys&) = delete;
    Keys& operator=(const Keys&) = delete;
    ~Keys() {
        capture(false);
        apply(false, {}, {}, {}, {}, {});
    }

    void apply(bool brightness_keys, std::optional<KeyBinding> up, std::optional<KeyBinding> down,
               std::optional<KeyBinding> toggle, std::optional<KeyBinding> focus,
               const std::vector<std::optional<KeyBinding>>& profiles);
    // Reports every key pressed, including the ones Windows would take before any window.
    void capture(bool on);
    bool handle(UINT message, WPARAM wparam, LPARAM lparam);

private:
    void raw_input(HRAWINPUT input);
    void run(int action);
    void listen();  // raw input, only the channels something needs
    void raw_key(unsigned key);   // a consumer usage or a device report
    void offer(unsigned modifiers, unsigned key);  // to the field being chosen
    void device_report(HANDLE device, const RID_DEVICE_INFO_HID& info, const BYTE* report, DWORD size);

    HWND window_;
    KeyCallbacks callbacks_;
    bool brightness_ = false;
    bool capturing_ = false;
    std::vector<std::pair<int, KeyBinding>> raw_keys_;  // assigned keys that arrive as raw input
    bool device_keys_ = false;
    std::vector<std::pair<unsigned short, unsigned short>> listening_;  // HID page and usage
    std::vector<HANDLE> noisy_;  // channels that talk without being touched
    unsigned long long capture_started_ = 0;
    KeyBinding waiting_;  // a device report, unless an ordinary key follows
    std::vector<unsigned short> held_;
    int direction_ = 0;
};

}  // namespace monilux
