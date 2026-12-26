#include "platform/cleaning.h"

#include <windowsx.h>

#include <vector>

namespace monilux {
namespace {

constexpr wchar_t kClass[] = L"Monilux.Cleaning";
constexpr UINT_PTR kTimer = 1;

std::vector<HWND> g_windows;  // the first one is on the main screen and carries the words
HHOOK g_hook = nullptr;
CleaningText g_text;
ULONGLONG g_until = 0, g_shown = 0;
HWND g_owner = nullptr;
UINT g_message = 0;

// What was held down when it began has to come up again.
LRESULT CALLBACK swallow(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION && (wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN)) return 1;
    return CallNextHookEx(g_hook, code, wparam, lparam);
}

int scaled(HWND window, int size) { return MulDiv(size, static_cast<int>(GetDpiForWindow(window)), 96); }

RECT button_of(HWND window) {
    RECT all{};
    GetClientRect(window, &all);
    const int x = (all.left + all.right) / 2, y = (all.top + all.bottom) / 2;
    return {x - scaled(window, 90), y + scaled(window, 30), x + scaled(window, 90), y + scaled(window, 74)};
}

RECT words_of(HWND window) {
    RECT words{};
    GetClientRect(window, &words);
    const int top = button_of(window).top;
    words.top = top - scaled(window, 70);
    words.bottom = top - scaled(window, 16);
    return words;
}

ULONGLONG seconds_left() {
    const ULONGLONG now = GetTickCount64();
    return now < g_until ? (g_until - now + 999) / 1000 : 0;
}

// Dim, so that the dust on the rest of the screen is what one sees.
void paint(HWND window) {
    PAINTSTRUCT paint_info;
    const HDC dc = BeginPaint(window, &paint_info);
    RECT all{};
    GetClientRect(window, &all);
    FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    if (!g_windows.empty() && window == g_windows.front()) {
        const HFONT font = CreateFontW(-scaled(window, 18), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        const HGDIOBJ old_font = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(150, 150, 158));
        const UINT direction = g_text.rtl ? DT_RTLREADING : 0u;
        const RECT button = button_of(window);
        RECT words = words_of(window);
        const std::wstring line = g_text.title + L"  \u00B7  " + std::to_wstring(seconds_left());
        DrawTextW(dc, line.c_str(), -1, &words, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | direction);
        const HPEN pen = CreatePen(PS_SOLID, scaled(window, 1), RGB(90, 90, 98));
        const HGDIOBJ old_pen = SelectObject(dc, pen), old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        RoundRect(dc, button.left, button.top, button.right, button.bottom, scaled(window, 14), scaled(window, 14));
        RECT inside = button;
        DrawTextW(dc, g_text.finish.c_str(), -1, &inside, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | direction);
        SelectObject(dc, old_brush);
        SelectObject(dc, old_pen);
        SelectObject(dc, old_font);
        DeleteObject(pen);
        DeleteObject(font);
    }
    EndPaint(window, &paint_info);
}

LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_PAINT:
        paint(window);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        if (const ULONGLONG left = seconds_left(); !left) stop_cleaning();
        else if (left != g_shown) {
            g_shown = left;
            const RECT words = words_of(window);
            InvalidateRect(window, &words, FALSE);
        }
        return 0;
    case WM_LBUTTONUP: {
        const RECT button = button_of(window);
        if (!g_windows.empty() && window == g_windows.front() && PtInRect(&button, {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)})) stop_cleaning();
        return 0;
    }
    case WM_DISPLAYCHANGE:  // the windows no longer fit the screens
    case WM_CLOSE:
        stop_cleaning();
        return 0;
    default:
        return DefWindowProcW(window, message, wparam, lparam);
    }
}

BOOL CALLBACK cover(HMONITOR monitor, HDC, LPRECT, LPARAM) {
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info)) return TRUE;
    const RECT& at = info.rcMonitor;
    const HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kClass, g_text.title.c_str(), WS_POPUP, at.left, at.top,
                                        at.right - at.left, at.bottom - at.top, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window) return TRUE;
    if (info.dwFlags & MONITORINFOF_PRIMARY) g_windows.insert(g_windows.begin(), window);
    else g_windows.push_back(window);
    return TRUE;
}

}  // namespace

bool cleaning() { return !g_windows.empty(); }

bool start_cleaning(int seconds, const CleaningText& text, HWND window, UINT message) {
    if (cleaning()) return true;
    WNDCLASSW window_class{};
    window_class.lpfnWndProc = proc;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = kClass;
    RegisterClassW(&window_class);  // fails harmlessly when already registered
    g_text = text;
    g_owner = window;
    g_message = message;
    g_until = GetTickCount64() + static_cast<ULONGLONG>(seconds) * 1000;
    EnumDisplayMonitors(nullptr, nullptr, cover, 0);
    if (g_windows.empty()) return false;
    // The keyboard is given back by the timer, so there is no lock without one.
    if (!SetTimer(g_windows.front(), kTimer, 250, nullptr)) {
        stop_cleaning();
        return false;
    }
    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, swallow, GetModuleHandleW(nullptr), 0);
    for (const HWND each : g_windows) ShowWindow(each, SW_SHOWNOACTIVATE);
    SetForegroundWindow(g_windows.front());
    return true;
}

void stop_cleaning() {
    if (g_hook) UnhookWindowsHookEx(g_hook);
    g_hook = nullptr;
    const std::vector<HWND> windows = std::move(g_windows);
    g_windows.clear();
    for (const HWND window : windows) DestroyWindow(window);
    if (!windows.empty() && g_owner) PostMessageW(g_owner, g_message, 0, 0);
}

}  // namespace monilux
