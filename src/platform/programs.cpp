#include "platform/programs.h"

#include <algorithm>

namespace monilux {
namespace {

HWINEVENTHOOK g_hook = nullptr, g_moves = nullptr;
HWND g_window = nullptr;
UINT g_message = 0;
HANDLE g_wait = nullptr, g_process = nullptr;
HWND g_exit_window = nullptr;
UINT g_exit_message = 0;

void CALLBACK on_exit(void*, BOOLEAN) { PostMessageW(g_exit_window, g_exit_message, 0, 0); }

void CALLBACK on_foreground(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG, DWORD, DWORD) {
    if (object == OBJID_WINDOW && window) PostMessageW(g_window, g_message, reinterpret_cast<WPARAM>(window), 0);
}

BOOL CALLBACK collect(HWND window, LPARAM found) {
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) || !GetWindowTextLengthW(window)) return TRUE;
    if (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process == GetCurrentProcessId()) return TRUE;
    if (std::wstring name = program_of(window); !name.empty()) {
        reinterpret_cast<std::vector<std::wstring>*>(found)->push_back(std::move(name));
    }
    return TRUE;
}

}  // namespace

std::wstring program_of(HWND window) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
    if (!handle) return {};
    wchar_t path[MAX_PATH];
    DWORD length = MAX_PATH;
    const bool known = QueryFullProcessImageNameW(handle, 0, path, &length) != FALSE;
    CloseHandle(handle);
    if (!known) return {};
    const std::wstring full(path, length);
    return full.substr(full.find_last_of(L'\\') + 1);
}

std::vector<std::wstring> open_programs() {
    std::vector<std::wstring> found;
    EnumWindows(collect, reinterpret_cast<LPARAM>(&found));
    std::sort(found.begin(), found.end(),
              [](const std::wstring& a, const std::wstring& b) { return lstrcmpiW(a.c_str(), b.c_str()) < 0; });
    found.erase(std::unique(found.begin(), found.end()), found.end());
    return found;
}

void watch_exit(HWND of, HWND window, UINT message) {
    if (g_wait) UnregisterWaitEx(g_wait, INVALID_HANDLE_VALUE);  // returns after a running callback
    if (g_process) CloseHandle(g_process);
    g_wait = g_process = nullptr;
    if (!of) return;
    DWORD process = 0;
    GetWindowThreadProcessId(of, &process);
    g_process = OpenProcess(SYNCHRONIZE, FALSE, process);
    if (!g_process) return;
    g_exit_window = window;
    g_exit_message = message;
    if (!RegisterWaitForSingleObject(&g_wait, g_process, on_exit, nullptr, INFINITE, WT_EXECUTEONLYONCE)) g_wait = nullptr;
}

void watch_foreground(bool watch, HWND window, UINT message, bool moves) {
    g_window = window;
    g_message = message;
    if (watch && !g_hook) {
        g_hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, on_foreground, 0, 0,
                                 WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    } else if (!watch && g_hook) {
        UnhookWinEvent(g_hook);
        g_hook = nullptr;
    }
    if (watch && moves && !g_moves) {
        g_moves = SetWinEventHook(EVENT_SYSTEM_MOVESIZEEND, EVENT_SYSTEM_MOVESIZEEND, nullptr, on_foreground, 0, 0,
                                  WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    } else if (g_moves && !(watch && moves)) {
        UnhookWinEvent(g_moves);
        g_moves = nullptr;
    }
}

}  // namespace monilux
