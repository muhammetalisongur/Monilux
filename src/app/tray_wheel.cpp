#include "app/tray_wheel.h"

namespace monilux {
namespace {

HHOOK g_hook = nullptr;
HWND g_window = nullptr;
UINT g_message = 0;
RECT g_icon{};

LRESULT CALLBACK on_mouse(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION) {
        const auto& mouse = *reinterpret_cast<const MSLLHOOKSTRUCT*>(lparam);
        if (!PtInRect(&g_icon, mouse.pt)) {
            TrayWheel::stop();
            PostMessageW(g_window, g_message, 0, 1);
        } else if (wparam == WM_MOUSEWHEEL) {
            const auto delta = static_cast<short>(HIWORD(mouse.mouseData));
            PostMessageW(g_window, g_message, static_cast<WPARAM>(delta), 0);
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

}  // namespace

void TrayWheel::watch(HWND window, UINT message, const RECT& icon) {
    g_window = window;
    g_message = message;
    g_icon = icon;
    if (!g_hook) g_hook = SetWindowsHookExW(WH_MOUSE_LL, on_mouse, GetModuleHandleW(nullptr), 0);
}

void TrayWheel::stop() {
    if (g_hook) {
        UnhookWindowsHookEx(g_hook);
        g_hook = nullptr;
    }
}

}  // namespace monilux
