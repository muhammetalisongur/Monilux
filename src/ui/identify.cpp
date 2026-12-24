#include "ui/identify.h"

#include <windows.h>
#include <dwmapi.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <memory>

#include "platform/displays.h"

namespace monilux {
namespace {

constexpr wchar_t kClass[] = L"Monilux.Identify";
constexpr UINT_PTR kTimer = 1;
constexpr UINT kShownMs = 3000;

LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* text = reinterpret_cast<std::wstring*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_CREATE:
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(reinterpret_cast<const CREATESTRUCTW*>(lparam)->lpCreateParams));
        SetTimer(window, kTimer, kShownMs, nullptr);
        return 0;
    case WM_TIMER:
        DestroyWindow(window);
        return 0;
    case WM_NCDESTROY:
        delete text;
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        break;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        const HDC dc = BeginPaint(window, &paint);
        RECT area;
        GetClientRect(window, &area);
        const HBRUSH back = CreateSolidBrush(RGB(0x20, 0x20, 0x22));
        FillRect(dc, &area, back);
        DeleteObject(back);
        const UINT dpi = GetDpiForWindow(window);
        const HFONT font = CreateFontW(-MulDiv(34, dpi, 96), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                                       CLEARTYPE_QUALITY, 0, L"Segoe UI Variable Display");
        const HGDIOBJ before = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(0xFF, 0x98, 0x3D));
        if (text) DrawTextW(dc, text->c_str(), -1, &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(dc, before);
        DeleteObject(font);
        EndPaint(window, &paint);
        return 0;
    }
    default: break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

}  // namespace

void identify_monitors(const std::map<std::wstring, std::wstring>& names) {
    std::map<std::wstring, std::wstring> signs;  // by the desktop picture they show
    for (const Display& display : active_displays()) {
        const auto name = names.find(display.id);
        if (name == names.end()) continue;
        std::wstring& sign = signs[display.gdi_device];
        sign += (sign.empty() ? L"" : L"  +  ") + name->second;
    }
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{sizeof(window_class)};
    window_class.lpfnWndProc = proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = kClass;
    RegisterClassExW(&window_class);
    while (const HWND old = FindWindowExW(nullptr, nullptr, kClass, nullptr)) {
        if (!DestroyWindow(old)) break;  // pressed again: start over
    }

    struct Request {
        const std::map<std::wstring, std::wstring>& signs;
        HINSTANCE instance;
    } request{signs, instance};
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM param) -> BOOL {
        const auto& wanted = *reinterpret_cast<const Request*>(param);
        MONITORINFOEXW info{};
        info.cbSize = sizeof(info);
        if (!GetMonitorInfoW(monitor, &info)) return TRUE;
        const auto sign = wanted.signs.find(info.szDevice);
        if (sign == wanted.signs.end()) return TRUE;
        UINT x = 96, y = 96;
        GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &x, &y);
        const RECT& work = info.rcWork;
        const int width = std::min<int>(MulDiv(560, x, 96), work.right - work.left), height = MulDiv(120, x, 96);
        auto text = std::make_unique<std::wstring>(sign->second);
        const HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClass, L"", WS_POPUP,
                                            (work.left + work.right - width) / 2, (work.top + work.bottom - height) / 2, width,
                                            height, nullptr, nullptr, wanted.instance, text.get());
        if (!window) return TRUE;
        text.release();  // the window frees it
        const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
        DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
        ShowWindow(window, SW_SHOWNOACTIVATE);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&request));
}

}  // namespace monilux
