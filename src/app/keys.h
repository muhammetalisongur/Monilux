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
};

// Brightness keys through raw input; assigned keys as hot keys. A keyboard hook exists only
// for an assigned key that Windows refuses to register.
class Keys {
public:
    Keys(HWND window, KeyCallbacks callbacks) : window_(window), callbacks_(std::move(callbacks)) {}
    Keys(const Keys&) = delete;
    Keys& operator=(const Keys&) = delete;
    ~Keys() { apply(false, {}, {}, {}, {}, {}); }

    void apply(bool brightness_keys, std::optional<KeyBinding> up, std::optional<KeyBinding> down,
               std::optional<KeyBinding> toggle, std::optional<KeyBinding> focus,
               const std::vector<std::optional<KeyBinding>>& profiles);
    bool handle(UINT message, WPARAM wparam, LPARAM lparam);

private:
    void raw_input(HRAWINPUT input);
    void run(int action);

    HWND window_;
    KeyCallbacks callbacks_;
    bool raw_ = false;
    int direction_ = 0;
};

}  // namespace monilux
