#include "app/keys.h"

#include <hidsdi.h>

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

unsigned current_modifiers() {
    const auto down = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
    return (down(VK_MENU) ? kAlt : 0) | (down(VK_CONTROL) ? kControl : 0) | (down(VK_SHIFT) ? kShift : 0) |
           (down(VK_LWIN) || down(VK_RWIN) ? kWin : 0);
}

LRESULT CALLBACK on_key(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION) {
        const auto& key = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
        const bool pressed = wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN;
        for (int action = 0; action < kActions; ++action) {
            if (!g_hooked[action] || g_hooked[action]->key != key.vkCode) continue;
            if (pressed && g_hooked[action]->modifiers == current_modifiers()) {
                // The power key must not repeat while held.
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
    if (brightness_keys != raw_) {
        const RAWINPUTDEVICE device{kConsumerPage, 0x01, static_cast<DWORD>(brightness_keys ? RIDEV_INPUTSINK : RIDEV_REMOVE),
                                    brightness_keys ? window_ : nullptr};
        if (RegisterRawInputDevices(&device, 1, sizeof(device))) raw_ = brightness_keys;
    }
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
        const UINT repeat = action >= 2 ? MOD_NOREPEAT : 0;
        if (!RegisterHotKey(window_, kHotKeyBase + action, binding->modifiers | repeat, binding->key)) {
            g_hooked[action] = binding;
            need_hook = true;
        }
    }
    if (need_hook) g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, on_key, GetModuleHandleW(nullptr), 0);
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
        for (ULONG u = 0; u < count; ++u) {
            if (usages[u] == kBrightnessUp) pressed = 1;
            if (usages[u] == kBrightnessDown) pressed = -1;
        }
        if (pressed == direction_) continue;
        direction_ = pressed;
        if (callbacks_.brightness) callbacks_.brightness(pressed);
    }
}

}  // namespace monilux
