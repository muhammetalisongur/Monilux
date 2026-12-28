#include "app/keys.h"

#include <hidsdi.h>

#include <algorithm>
#include <iterator>
#include <vector>

namespace monilux {
namespace {

constexpr USAGE kConsumerPage = 0x0C;
constexpr USAGE kBrightnessUp = 0x6F, kBrightnessDown = 0x70;
constexpr int kActions = 64;
constexpr int kHotKeyBase = 1;
constexpr UINT_PTR kDeviceTimer = 0x4B01;
constexpr UINT kDeviceWait = 200, kSettle = 600;  // ms

// State of the fallback hook; there is one Keys object per process.
HHOOK g_hook = nullptr;
HWND g_target = nullptr;
UINT g_message = 0;
std::optional<KeyBinding> g_hooked[kActions];
bool g_repeats[kActions]{};
bool g_down[256]{};
HHOOK g_capture = nullptr;
UINT g_captured = 0;
bool g_eaten[256]{};
NumericPad g_pad;
unsigned g_choosing = 0, g_windows = 0;  // modifiers held while a key is chosen; which Windows keys
HHOOK g_mouse = nullptr;
HHOOK g_capture_mouse = nullptr;
std::optional<KeyBinding> g_buttons[kActions];
bool g_button_down[8]{};
bool g_button_eaten[8]{};
ULONGLONG g_tilted = 0;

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

// Keys some keyboards send with no key code are told apart by their scan code.
unsigned key_of(const KBDLLHOOKSTRUCT& key) {
    if (key.vkCode != 0 && key.vkCode != 0xFF) return key.vkCode;
    return kScanKey | (key.scanCode & 0xFF) | ((key.flags & LLKHF_EXTENDED) ? 0x100 : 0);
}

struct Button {
    unsigned key;
    bool pressed;
};

// Middle, back, forward and a tilted wheel. The two main buttons are never touched.
std::optional<Button> button_of(WPARAM message, const MSLLHOOKSTRUCT& mouse) {
    switch (message) {
    case WM_MBUTTONDOWN: return Button{VK_MBUTTON, true};
    case WM_MBUTTONUP: return Button{VK_MBUTTON, false};
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP:
        return Button{static_cast<unsigned>(HIWORD(mouse.mouseData) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2), message == WM_XBUTTONDOWN};
    case WM_MOUSEHWHEEL:
        return Button{kTiltKey | (static_cast<short>(HIWORD(mouse.mouseData)) < 0 ? 1u : 2u), true};
    default: return std::nullopt;
    }
}

LRESULT CALLBACK on_capture_mouse(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION && wparam != WM_MOUSEMOVE) {
        if (const auto button = button_of(wparam, *reinterpret_cast<const MSLLHOOKSTRUCT*>(lparam))) {
            const bool tilt = (button->key & kTiltKey) != 0;
            const unsigned slot = tilt ? 7 : button->key;
            if (button->pressed) {
                mask_windows_key();
                PostMessageW(g_target, g_captured, button->key, current_modifiers());
                g_button_eaten[slot] = !tilt;
                return 1;
            }
            if (g_button_eaten[slot]) {
                g_button_eaten[slot] = false;
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

LRESULT CALLBACK on_mouse(int code, WPARAM wparam, LPARAM lparam) {
    // Every movement passes through here, so it leaves at once.
    if (code == HC_ACTION && wparam != WM_MOUSEMOVE) {
        if (const auto button = button_of(wparam, *reinterpret_cast<const MSLLHOOKSTRUCT*>(lparam))) {
            const bool tilt = (button->key & kTiltKey) != 0;
            const unsigned slot = tilt ? 7 : button->key;
            if (!button->pressed) {
                if (g_button_down[slot]) {
                    g_button_down[slot] = false;
                    return 1;
                }
            } else {
                for (int action = 0; action < kActions; ++action) {
                    if (!g_buttons[action] || *g_buttons[action] != KeyBinding{current_modifiers(), button->key}) continue;
                    mask_windows_key();
                    // A held tilt repeats; only the brightness should follow that.
                    const ULONGLONG now = GetTickCount64();
                    if (!tilt || g_repeats[action] || now - g_tilted > 500) PostMessageW(g_target, g_message, action, 0);
                    if (tilt) g_tilted = now;
                    else g_button_down[slot] = true;
                    return 1;
                }
            }
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

// Channels besides the consumer one that a key press can arrive on: a maker's own, telephony
// (microphone mute) and the system and radio buttons. Touch surfaces stream constantly.
bool key_channel(unsigned page, unsigned usage) {
    return page >= 0xFF00 || page == 0x0B || (page == 0x01 && (usage == 0x80 || usage == 0x0C));
}

std::vector<std::pair<unsigned short, unsigned short>> key_channels() {
    std::vector<std::pair<unsigned short, unsigned short>> result;
    UINT count = 0;
    if (GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST)) != 0 || !count) return result;
    std::vector<RAWINPUTDEVICELIST> devices(count);
    const UINT found = GetRawInputDeviceList(devices.data(), &count, sizeof(RAWINPUTDEVICELIST));
    if (found == static_cast<UINT>(-1)) return result;
    for (UINT i = 0; i < found; ++i) {
        RID_DEVICE_INFO info{};
        info.cbSize = sizeof(info);
        UINT size = sizeof(info);
        if (devices[i].dwType != RIM_TYPEHID ||
            GetRawInputDeviceInfoW(devices[i].hDevice, RIDI_DEVICEINFO, &info, &size) == static_cast<UINT>(-1) ||
            !key_channel(info.hid.usUsagePage, info.hid.usUsage)) {
            continue;
        }
        const std::pair channel{info.hid.usUsagePage, info.hid.usUsage};
        if (std::find(result.begin(), result.end(), channel) == result.end()) result.push_back(channel);
    }
    return result;
}

// The modifiers after this event, which the state of the keys does not know yet.
unsigned modifiers_after(DWORD key, bool pressed) {
    if (key == VK_LWIN || key == VK_RWIN) {
        const unsigned bit = key == VK_LWIN ? 1 : 2;
        g_windows = pressed ? g_windows | bit : g_windows & ~bit;
    }
    unsigned held = current_modifiers() | (g_windows ? kWin : 0);
    const struct { DWORD left, right; unsigned bit; } sides[] = {{VK_LSHIFT, VK_RSHIFT, kShift}, {VK_LCONTROL, VK_RCONTROL, kControl}, {VK_LMENU, VK_RMENU, kAlt}};
    for (const auto& side : sides) {
        if (key != side.left && key != side.right) continue;
        const bool other = (GetAsyncKeyState(static_cast<int>(key == side.left ? side.right : side.left)) & 0x8000) != 0;
        held = pressed || other ? held | side.bit : held & ~side.bit;
    }
    return held;
}

LRESULT CALLBACK on_capture(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION) {
        const auto& key = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
        const DWORD code_of = key.vkCode & 0xFF;
        const bool pressed = wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN;
        if (g_pad.hides(code_of, key.scanCode)) return CallNextHookEx(nullptr, code, wparam, lparam);
        if (is_modifier(code_of)) {
            const unsigned held = modifiers_after(code_of, pressed);
            if (held != g_choosing) PostMessageW(g_target, g_captured, 0, held);
            g_choosing = held;
            // Kept from Windows, or Start would open over the page when it is let go.
            if (code_of == VK_LWIN || code_of == VK_RWIN) return 1;
        }
        const unsigned modifiers = current_modifiers() | (g_windows ? kWin : 0);
        // The ways out of the window keep working.
        const bool leaving = (modifiers & kAlt) && (code_of == VK_TAB || code_of == VK_F4);
        if (!is_modifier(code_of) && code_of != 0xE8 && !leaving) {
            if (pressed) {
                mask_windows_key();
                const KeyBinding real = g_pad.real({modifiers, key_of(key)}, (key.flags & LLKHF_EXTENDED) != 0);
                if (!g_eaten[code_of]) PostMessageW(g_target, g_captured, real.key, real.modifiers);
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
        if (g_pad.hides(key.vkCode, key.scanCode)) return CallNextHookEx(nullptr, code, wparam, lparam);
        const KeyBinding real = g_pad.real({current_modifiers(), key_of(key)}, (key.flags & LLKHF_EXTENDED) != 0);
        // By its code: the modifiers may have been let go first.
        if (!pressed && g_down[key.vkCode & 0xFF]) {
            g_down[key.vkCode & 0xFF] = false;
            return 1;
        }
        for (int action = 0; pressed && action < kActions; ++action) {
            if (g_hooked[action] && *g_hooked[action] == real) {
                mask_windows_key();
                if (g_repeats[action] || !g_down[key.vkCode & 0xFF]) PostMessageW(g_target, g_message, action, 0);
                g_down[key.vkCode & 0xFF] = true;
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

}  // namespace

void Keys::apply(bool brightness_keys, const std::vector<KeyJob>& jobs) {
    brightness_ = brightness_keys;
    raw_keys_.clear();
    device_keys_ = false;
    if (g_mouse) {
        UnhookWindowsHookEx(g_mouse);
        g_mouse = nullptr;
    }
    if (g_hook) {
        UnhookWindowsHookEx(g_hook);
        g_hook = nullptr;
    }
    g_target = window_;
    g_message = RegisterWindowMessageW(L"Monilux.HookedKey");
    bool need_hook = false, need_mouse = false;
    for (int action = 0; action < kActions; ++action) {
        UnregisterHotKey(window_, kHotKeyBase + action);
        g_hooked[action].reset();
        g_buttons[action].reset();
        g_repeats[action] = false;
        if (action >= static_cast<int>(jobs.size())) continue;
        const auto& binding = jobs[action].binding;
        g_repeats[action] = jobs[action].repeats;
        if (!binding || is_reserved(*binding)) continue;
        const KeyKind kind = key_kind(binding->key);
        if (kind == KeyKind::consumer || kind == KeyKind::device) {
            raw_keys_.emplace_back(action, *binding);
            device_keys_ = device_keys_ || kind == KeyKind::device;
            continue;
        }
        if (kind == KeyKind::mouse) {
            g_buttons[action] = binding;
            need_mouse = true;
            continue;
        }
        if (kind == KeyKind::scan) {
            g_hooked[action] = binding;
            need_hook = true;
            continue;
        }
        const UINT repeat = jobs[action].repeats ? 0 : MOD_NOREPEAT;
        if (on_numeric_pad(*binding) || !RegisterHotKey(window_, kHotKeyBase + action, binding->modifiers | repeat, binding->key)) {
            g_hooked[action] = binding;
            need_hook = true;
        }
    }
    if (need_hook) {
        g_pad = {};
        std::fill(std::begin(g_down), std::end(g_down), false);
    }
    if (need_hook) g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, on_key, GetModuleHandleW(nullptr), 0);
    if (need_mouse) g_mouse = SetWindowsHookExW(WH_MOUSE_LL, on_mouse, GetModuleHandleW(nullptr), 0);
    listen();
}

void Keys::listen() {
    std::vector<std::pair<unsigned short, unsigned short>> wanted;
    if (capturing_ || device_keys_) wanted = key_channels();
    if (brightness_ || capturing_ || !raw_keys_.empty()) wanted.emplace_back(kConsumerPage, static_cast<unsigned short>(1));
    const auto set = [this](const std::pair<unsigned short, unsigned short>& channel, bool on) {
        const RAWINPUTDEVICE device{channel.first, channel.second, static_cast<DWORD>(on ? RIDEV_INPUTSINK : RIDEV_REMOVE),
                                    on ? window_ : nullptr};
        return RegisterRawInputDevices(&device, 1, sizeof(device)) != FALSE;
    };
    for (const auto& channel : listening_) {
        if (std::find(wanted.begin(), wanted.end(), channel) == wanted.end()) set(channel, false);
    }
    std::erase_if(wanted, [&](const auto& channel) {
        return std::find(listening_.begin(), listening_.end(), channel) == listening_.end() && !set(channel, true);
    });
    listening_ = std::move(wanted);
}

void Keys::capture(bool on) {
    if (g_capture) {
        UnhookWindowsHookEx(g_capture);
        g_capture = nullptr;
    }
    if (g_capture_mouse) {
        UnhookWindowsHookEx(g_capture_mouse);
        g_capture_mouse = nullptr;
    }
    KillTimer(window_, kDeviceTimer);
    noisy_.clear();
    capture_started_ = GetTickCount64();
    capturing_ = on;
    if (on) {
        g_target = window_;
        g_captured = RegisterWindowMessageW(L"Monilux.CapturedKey");
        std::fill(std::begin(g_eaten), std::end(g_eaten), false);
        g_choosing = g_windows = 0;
        g_pad = {};
        g_capture = SetWindowsHookExW(WH_KEYBOARD_LL, on_capture, GetModuleHandleW(nullptr), 0);
        std::fill(std::begin(g_button_eaten), std::end(g_button_eaten), false);
        g_capture_mouse = SetWindowsHookExW(WH_MOUSE_LL, on_capture_mouse, GetModuleHandleW(nullptr), 0);
    }
    listen();
}

void Keys::offer(unsigned modifiers, unsigned key) {
    KillTimer(window_, kDeviceTimer);
    if (capturing_ && callbacks_.captured) callbacks_.captured(modifiers, key);
}

void Keys::raw_key(unsigned key) {
    const KeyBinding now{current_modifiers(), key};
    if (capturing_) {
        offer(now.modifiers, now.key);
        return;
    }
    for (const auto& [action, binding] : raw_keys_) {
        if (binding == now) {
            if (callbacks_.assigned) callbacks_.assigned(action);
            return;
        }
    }
}

void Keys::device_report(HANDLE device, const RID_DEVICE_INFO_HID& info, const BYTE* report, DWORD size) {
    // Nothing after the report number: the release of whatever was pressed.
    if (size < 2 || std::all_of(report + 1, report + size, [](BYTE byte) { return byte == 0; })) return;
    unsigned hash = 2166136261u;
    const auto mix = [&hash](unsigned value) { hash = (hash ^ value) * 16777619u; };
    for (const unsigned value : {static_cast<unsigned>(info.dwVendorId), static_cast<unsigned>(info.dwProductId),
                                 static_cast<unsigned>(info.usUsagePage), static_cast<unsigned>(info.usUsage)}) {
        mix(value);
    }
    for (DWORD i = 0; i < size; ++i) mix(report[i]);
    const unsigned key = kDeviceKey | hash;
    if (!capturing_) {
        raw_key(key);
        return;
    }
    if (std::find(noisy_.begin(), noisy_.end(), device) != noisy_.end()) return;
    if (GetTickCount64() - capture_started_ < kSettle) {
        noisy_.push_back(device);
        return;
    }
    // Some keys report here and also send an ordinary key, which is the better one to keep.
    waiting_ = {current_modifiers(), key};
    SetTimer(window_, kDeviceTimer, kDeviceWait, nullptr);
}

bool Keys::handle(UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_HOTKEY && wparam >= kHotKeyBase && wparam < kHotKeyBase + kActions) {
        if (callbacks_.assigned) callbacks_.assigned(static_cast<int>(wparam) - kHotKeyBase);
        return true;
    }
    if (g_message && message == g_message) {
        if (callbacks_.assigned) callbacks_.assigned(static_cast<int>(wparam));
        return true;
    }
    if (g_captured && message == g_captured) {
        if (wparam) offer(static_cast<unsigned>(lparam), static_cast<unsigned>(wparam));
        else if (capturing_ && callbacks_.captured) callbacks_.captured(static_cast<unsigned>(lparam), 0);
        return true;
    }
    if (message == WM_TIMER && wparam == kDeviceTimer) {
        offer(waiting_.modifiers, waiting_.key);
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

    RID_DEVICE_INFO info{};
    info.cbSize = sizeof(info);
    UINT info_size = sizeof(info);
    if (GetRawInputDeviceInfoW(raw->header.hDevice, RIDI_DEVICEINFO, &info, &info_size) == static_cast<UINT>(-1)) return;
    if (info.hid.usUsagePage != kConsumerPage) {
        if (!key_channel(info.hid.usUsagePage, info.hid.usUsage)) return;
        for (DWORD i = 0; i < raw->data.hid.dwCount; ++i) {
            device_report(raw->header.hDevice, info.hid, raw->data.hid.bRawData + i * raw->data.hid.dwSizeHid, raw->data.hid.dwSizeHid);
        }
        return;
    }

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
                raw_key(kHidKey | usage);
            }
        }
        held_ = std::move(held);
        if (!brightness_ || pressed == direction_) continue;
        direction_ = pressed;
        if (callbacks_.brightness) callbacks_.brightness(pressed);
    }
}

}  // namespace monilux
