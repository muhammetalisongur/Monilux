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

// Brightness keys through raw input; assigned keys as hot keys. A keyboard hook exists only
// for an assigned key that Windows refuses to register, and while a key is being chosen.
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
    void listen();  // raw consumer input, only while something needs it
    void usage_pressed(unsigned usage);

    HWND window_;
    KeyCallbacks callbacks_;
    bool raw_ = false;
    bool brightness_ = false;
    bool capturing_ = false;
    std::vector<std::pair<int, KeyBinding>> usages_;  // assigned keys without a key code
    std::vector<unsigned short> held_;
    int direction_ = 0;
};

}  // namespace monilux
