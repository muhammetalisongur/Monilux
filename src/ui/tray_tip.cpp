#include "ui/tray_tip.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>

#include <algorithm>

namespace monilux {

void TrayTip::show(HWND owner, const std::wstring& text, const RECT& icon, bool dark, bool rtl) {
    const bool fresh = !window_;
    TTTOOLINFOW tool{sizeof(tool)};
    tool.uFlags = TTF_TRACK | TTF_ABSOLUTE | TTF_TRANSPARENT | (rtl ? TTF_RTLREADING : 0u);
    tool.hwnd = owner;
    tool.uId = 1;
    tool.lpszText = const_cast<wchar_t*>(text.c_str());
    if (fresh) {
        window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE, TOOLTIPS_CLASSW, nullptr,
                                  WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, icon.left, icon.top, 0, 0, owner, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
        if (!window_) return;
        if (dark) SetWindowTheme(window_, L"DarkMode_Explorer", nullptr);
        const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUNDSMALL;  // Windows 10 has none and says so
        DwmSetWindowAttribute(window_, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
        SendMessageW(window_, TTM_SETMAXTIPWIDTH, 0, 2000);  // without it the lines run together
        SendMessageW(window_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
        SendMessageW(window_, TTM_TRACKPOSITION, 0, MAKELPARAM(icon.left, icon.top));
        SendMessageW(window_, TTM_TRACKACTIVATE, TRUE, reinterpret_cast<LPARAM>(&tool));  // it has no size before
    } else {
        SendMessageW(window_, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&tool));
    }

    // Centred over the icon, or under it when the taskbar is at the top.
    RECT tip{};
    GetWindowRect(window_, &tip);
    const int width = tip.right - tip.left, height = tip.bottom - tip.top, gap = (icon.bottom - icon.top) / 4;
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromRect(&icon, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT& screen = monitor.rcMonitor;
    const int left = std::clamp<int>((icon.left + icon.right - width) / 2, screen.left, std::max<int>(screen.left, screen.right - width));
    const int above = icon.top - gap - height;
    const int top = above >= screen.top ? above : icon.bottom + gap;
    SendMessageW(window_, TTM_TRACKPOSITION, 0, MAKELPARAM(left, top));
}

void TrayTip::hide() {
    if (window_) DestroyWindow(window_);
    window_ = nullptr;
}

}  // namespace monilux
