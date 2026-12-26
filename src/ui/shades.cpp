#include "ui/shades.h"

#include <algorithm>
#include <vector>

#include "core/shade.h"
#include "platform/displays.h"

namespace monilux {
namespace {

constexpr wchar_t kClass[] = L"Monilux.Shade";
HWINEVENTHOOK g_hook = nullptr;
std::vector<HWND> g_layers;  // for the hook, which has no other way to know them

// Whatever came to the front or opened a menu may now be above the layer: back on top.
void CALLBACK on_front(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) { raise_shades(); }

HWND make_window(const RECT& area) {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{sizeof(window_class)};
    window_class.lpfnWndProc = DefWindowProcW;
    window_class.hInstance = instance;
    window_class.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    window_class.lpszClassName = kClass;
    RegisterClassExW(&window_class);
    const HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                        kClass, L"", WS_POPUP, area.left, area.top, area.right - area.left,
                                        area.bottom - area.top, nullptr, nullptr, instance, nullptr);
    if (!window) return nullptr;
    // Not a full-screen program: the taskbar stays above other windows, notifications go on.
    SetPropW(window, L"NonRudeHWND", reinterpret_cast<HANDLE>(TRUE));
#ifndef MONILUX_SHADE_IN_CAPTURES
    SetWindowDisplayAffinity(window, WDA_EXCLUDEFROMCAPTURE);  // screenshots and shared screens stay bright
#endif
    return window;
}

}  // namespace

void raise_shades() {
    // Not by walking the windows on the desktop: raising one changes the order being walked.
    for (const HWND window : g_layers) SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void Shades::set(const std::map<std::wstring, int>& shades) {
    std::map<std::wstring, int> wanted;
    for (const auto& [id, shade] : shades) {
        if (shade > 0) wanted[id] = shade;
    }
    if (wanted == wanted_) return;
    wanted_ = std::move(wanted);
    place();
}

void Shades::displays_changed() {
    if (wanted_.empty()) return;
    for (const auto& [picture, window] : windows_) DestroyWindow(window);
    windows_.clear();
    pictures_.clear();
    place();
}

void Shades::clear() { set({}); }

void Shades::place() {
    std::map<std::wstring, int> darkest;
    for (const auto& [id, shade] : wanted_) {
        if (!pictures_.contains(id)) {
            for (const Display& display : active_displays()) pictures_[display.id] = display.gdi_device;
        }
        const auto picture = pictures_.find(id);
        if (picture != pictures_.end()) darkest[picture->second] = std::max(darkest[picture->second], shade);
    }
    std::erase_if(windows_, [&](const auto& entry) {
        if (darkest.contains(entry.first)) return false;
        DestroyWindow(entry.second);
        return true;
    });
    for (const auto& [picture, shade] : darkest) {
        HWND& window = windows_[picture];
        if (!window) {
            DEVMODEW mode{};
            mode.dmSize = sizeof(mode);
            if (EnumDisplaySettingsExW(picture.c_str(), ENUM_CURRENT_SETTINGS, &mode, 0)) {
                const LONG left = mode.dmPosition.x, top = mode.dmPosition.y;
                window = make_window({left, top, left + static_cast<LONG>(mode.dmPelsWidth), top + static_cast<LONG>(mode.dmPelsHeight)});
            }
        }
        if (!window) {
            windows_.erase(picture);
            continue;
        }
        SetLayeredWindowAttributes(window, 0, static_cast<BYTE>(shade >= kBlack ? 255 : shade_alpha(shade)), LWA_ALPHA);
        ShowWindow(window, SW_SHOWNOACTIVATE);
    }
    g_layers.clear();
    for (const auto& [picture, window] : windows_) g_layers.push_back(window);
    if (!windows_.empty() && !g_hook) {
        g_hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_MENUPOPUPSTART, nullptr, on_front, 0, 0, WINEVENT_OUTOFCONTEXT);
    } else if (windows_.empty()) {
        if (g_hook) UnhookWinEvent(g_hook);
        g_hook = nullptr;
        pictures_.clear();
    }
}

}  // namespace monilux
