#include "app/keys.h"

#include <hidsdi.h>

#include <algorithm>
#include <iterator>
#include <vector>

namespace monilux {
namespace {

constexpr USAGE kConsumerPage = 0x0C;
constexpr USAGE kBrightnessUp = 0x6F, kBrightnessDown = 0x70;
constexpr int kProfileKeys = 32;
constexpr int kFocus = 3;
constexpr int kFirstProfile = 4;
constexpr int kActions = kFirstProfile + kProfileKeys;  // brighter, darker, power, focus, profiles
constexpr int kHotKeyBase = 1;

// State of the fallback hook; there is one Keys object per process.
HHOOK g_hook = nullptr;
HWND g_target = nullptr;
UINT g_message = 0;
std::optional<KeyBinding> g_hooked[kActions];
bool g_down[256]{};
HHOOK g_capture = nullptr;
UINT g_captured = 0;
bool g_eaten[256]{};

// Consumer usages that also arrive as a key code; the key code is the one that gets bound.
constexpr USAGE kHasKeyCode[] = {0x30,  0x32,  0xB5,  0xB6,  0xB7,  0xCD,  0xE2,  0xE9,  0xEA,  0x183,
                                 0x18A, 0x192, 0x194, 0x221, 0x223, 0x224, 0x225, 0x226, 0x227, 0x22A};

unsigned current_modifiers() {
    const auto down = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
    return (down(VK_MENU) ? kAlt : 0) | (down(VK_CONTROL) ? kControl : 0) | (down(VK_SHIFT) ? kShift : 0) |
           (down(VK_LWIN) || down(VK_RWIN) ? kWin : 0);
}

// Windows opens Start when the Windows key goes down and up with nothing between, which is what
// a swallowed combination looks like to it. An unassigned key in between prevents that.
void mask_windows_key() {
    if (!(current_modifiers() & kWin)) return;
    INPUT input[2]{};
    for (auto& entry : input) entry.type = INPUT_KEYBOARD, entry.ki.wVk = 0xE8;
    input[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, input, sizeof(INPUT));
}

bool is_modifier(DWORD key) {
    return (key >= VK_LSHIFT && key <= VK_RMENU) || key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU ||
           key == VK_LWIN || key == VK_RWIN;
}

LRESULT CALLBACK on_capture(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION) {
        const auto& key = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
        const DWORD code_of = key.vkCode & 0xFF;
        const bool pressed = wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN;
        const unsigned modifiers = current_modifiers();
        // The ways out of the window keep working.
        const bool leaving = (modifiers & kAlt) && (code_of == VK_TAB || code_of == VK_F4);
        if (!is_modifier(code_of) && code_of != 0xE8 && !leaving) {
            if (pressed) {
                mask_windows_key();
                if (!g_eaten[code_of]) PostMessageW(g_target, g_captured, code_of, modifiers);
                g_eaten[code_of] = true;
                return 1;
            }
            if (g_eaten[code_of]) {
                g_eaten[code_of] = false;
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

LRESULT CALLBACK on_key(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION) {
        const auto& key = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
        const bool pressed = wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN;
        for (int action = 0; action < kActions; ++action) {
            if (!g_hooked[action] || g_hooked[action]->key != key.vkCode) continue;
            if (pressed && g_hooked[action]->modifiers == current_modifiers()) {
                // The power key must not repeat while held.
                mask_windows_key();
                if (action < 2 || !g_down[key.vkCode & 0xFF]) PostMessageW(g_target, g_message, action, 0);
                g_down[key.vkCode & 0xFF] = true;
                return 1;
            }
            if (!pressed && g_down[key.vkCode & 0xFF]) {
                g_down[key.vkCode & 0xFF] = false;
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

}  // namespace

void Keys::apply(bool brightness_keys, std::optional<KeyBinding> up, std::optional<KeyBinding> down,
                 std::optional<KeyBinding> toggle, std::optional<KeyBinding> focus,
                 const std::vector<std::optional<KeyBinding>>& profiles) {
    brightness_ = brightness_keys;
    usages_.clear();
    if (g_hook) {
        UnhookWindowsHookEx(g_hook);
        g_hook = nullptr;
    }
    g_target = window_;
    g_message = RegisterWindowMessageW(L"Monilux.HookedKey");
    std::optional<KeyBinding> bindings[kActions] = {up, down, toggle, focus};
    for (std::size_t i = 0; i < profiles.size() && i < kProfileKeys; ++i) bindings[kFirstProfile + i] = profiles[i];
    bool need_hook = false;
    for (int action = 0; action < kActions; ++action) {
        UnregisterHotKey(window_, kHotKeyBase + action);
        g_hooked[action].reset();
        const auto& binding = bindings[action];
        if (!binding || is_reserved(*binding)) continue;
        if (binding->key & kHidKey) {
            usages_.emplace_back(action, *binding);
            continue;
        }
        const UINT repeat = action >= 2 ? MOD_NOREPEAT : 0;
        if (!RegisterHotKey(window_, kHotKeyBase + action, binding->modifiers | repeat, binding->key)) {
            g_hooked[action] = binding;
            need_hook = true;
        }
    }
    if (need_hook) g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, on_key, GetModuleHandleW(nullptr), 0);
    listen();
}

void Keys::listen() {
    const bool wanted = brightness_ || capturing_ || !usages_.empty();
    if (wanted == raw_) return;
    const RAWINPUTDEVICE device{kConsumerPage, 0x01, static_cast<DWORD>(wanted ? RIDEV_INPUTSINK : RIDEV_REMOVE),
                                wanted ? window_ : nullptr};
    if (RegisterRawInputDevices(&device, 1, sizeof(device))) raw_ = wanted;
}

void Keys::capture(bool on) {
    if (g_capture) {
        UnhookWindowsHookEx(g_capture);
        g_capture = nullptr;
    }
    capturing_ = on;
    if (on) {
        g_target = window_;
        g_captured = RegisterWindowMessageW(L"Monilux.CapturedKey");
        std::fill(std::begin(g_eaten), std::end(g_eaten), false);
        g_capture = SetWindowsHookExW(WH_KEYBOARD_LL, on_capture, GetModuleHandleW(nullptr), 0);
    }
    listen();
}

void Keys::usage_pressed(unsigned usage) {
    const KeyBinding pressed{current_modifiers(), kHidKey | usage};
    if (capturing_) {
        if (callbacks_.captured) callbacks_.captured(pressed.modifiers, pressed.key);
        return;
    }
    for (const auto& [action, binding] : usages_) {
        if (binding == pressed) {
            run(action);
            return;
        }
    }
}

void Keys::run(int action) {
    if (action >= kFirstProfile) {
        if (callbacks_.profile) callbacks_.profile(action - kFirstProfile);
    } else if (action == kFocus) {
        if (callbacks_.focus) callbacks_.focus();
    } else if (action == 2) {
        if (callbacks_.toggle_power) callbacks_.toggle_power();
    } else if (callbacks_.assigned) {
        callbacks_.assigned(action == 0 ? 1 : -1);
    }
}

bool Keys::handle(UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_HOTKEY && wparam >= kHotKeyBase && wparam < kHotKeyBase + kActions) {
        run(static_cast<int>(wparam) - kHotKeyBase);
        return true;
    }
    if (g_message && message == g_message) {
        run(static_cast<int>(wparam));
        return true;
    }
    if (g_captured && message == g_captured) {
        if (capturing_ && callbacks_.captured) callbacks_.captured(static_cast<unsigned>(lparam), static_cast<unsigned>(wparam));
        return true;
    }
    if (message == WM_INPUT) raw_input(reinterpret_cast<HRAWINPUT>(lparam));
    return false;  // raw input still goes to DefWindowProc for its cleanup
}

void Keys::raw_input(HRAWINPUT input) {
    UINT size = 0;
    if (GetRawInputData(input, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER)) != 0 || !size) return;
    std::vector<BYTE> buffer(size);
    if (GetRawInputData(input, RID_INPUT, buffer.data(), &size, sizeof(RAWINPUTHEADER)) != size) return;
    auto* raw = reinterpret_cast<RAWINPUT*>(buffer.data());
    if (raw->header.dwType != RIM_TYPEHID) return;

    UINT length = 0;
    GetRawInputDeviceInfoW(raw->header.hDevice, RIDI_PREPARSEDDATA, nullptr, &length);
    if (!length) return;
    std::vector<BYTE> preparsed(length);
    if (GetRawInputDeviceInfoW(raw->header.hDevice, RIDI_PREPARSEDDATA, preparsed.data(), &length) == static_cast<UINT>(-1)) return;

    for (DWORD i = 0; i < raw->data.hid.dwCount; ++i) {
        USAGE usages[16];
        ULONG count = ARRAYSIZE(usages);
        if (HidP_GetUsages(HidP_Input, kConsumerPage, 0, usages, &count,
                           reinterpret_cast<PHIDP_PREPARSED_DATA>(preparsed.data()),
                           reinterpret_cast<PCHAR>(raw->data.hid.bRawData + i * raw->data.hid.dwSizeHid),
                           raw->data.hid.dwSizeHid) != HIDP_STATUS_SUCCESS) {
            continue;
        }
        int pressed = 0;
        std::vector<unsigned short> held(usages, usages + count);
        for (const USAGE usage : held) {
            if (usage == kBrightnessUp) pressed = 1;
            else if (usage == kBrightnessDown) pressed = -1;
            else if (std::find(held_.begin(), held_.end(), usage) == held_.end() &&
                     std::find(std::begin(kHasKeyCode), std::end(kHasKeyCode), usage) == std::end(kHasKeyCode)) {
                usage_pressed(usage);
            }
        }
        held_ = std::move(held);
        if (!brightness_ || pressed == direction_) continue;
        direction_ = pressed;
        if (callbacks_.brightness) callbacks_.brightness(pressed);
    }
}

}  // namespace monilux
