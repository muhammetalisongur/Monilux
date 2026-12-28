#include "platform/programs.h"

#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <map>

#include "core/games.h"

namespace monilux {
namespace {

HWINEVENTHOOK g_hook = nullptr, g_moves = nullptr;
HWND g_window = nullptr;
UINT g_message = 0;
HANDLE g_wait = nullptr, g_process = nullptr;
HWND g_exit_window = nullptr;
UINT g_exit_message = 0;

struct Running {
    HANDLE process = nullptr, wait = nullptr;
    std::wstring name;
};
std::map<DWORD, Running> g_running;  // by process id, which stays taken while the handle is open
HWND g_running_window = nullptr;
UINT g_running_message = 0;

void CALLBACK on_running_exit(void* process, BOOLEAN) {
    PostMessageW(g_running_window, g_running_message, reinterpret_cast<WPARAM>(process), 0);
}

void CALLBACK on_exit(void*, BOOLEAN) { PostMessageW(g_exit_window, g_exit_message, 0, 0); }

void CALLBACK on_foreground(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG, DWORD, DWORD) {
    if (object == OBJID_WINDOW && window) PostMessageW(g_window, g_message, reinterpret_cast<WPARAM>(window), 0);
}

BOOL CALLBACK collect(HWND window, LPARAM found) {
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) || !GetWindowTextLengthW(window)) return TRUE;
    if (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process != GetCurrentProcessId()) reinterpret_cast<std::vector<HWND>*>(found)->push_back(window);
    return TRUE;
}

std::wstring path_of(HWND window) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
    if (!handle) return {};
    wchar_t path[MAX_PATH];
    DWORD length = MAX_PATH;
    const bool known = QueryFullProcessImageNameW(handle, 0, path, &length) != FALSE;
    CloseHandle(handle);
    return known ? std::wstring(path, length) : std::wstring{};
}

// The games that the game bar of Windows has come across.
std::vector<std::wstring> recorded_games() {
    std::vector<std::wstring> found;
    HKEY games = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"System\\GameConfigStore\\Children", 0, KEY_READ, &games) != ERROR_SUCCESS) return found;
    wchar_t name[128];
    for (DWORD i = 0;; ++i) {
        DWORD length = static_cast<DWORD>(std::size(name));
        if (RegEnumKeyExW(games, i, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        wchar_t path[MAX_PATH];
        DWORD size = sizeof(path);
        if (RegGetValueW(games, name, L"MatchedExeFullPath", RRF_RT_REG_SZ, nullptr, path, &size) == ERROR_SUCCESS) found.emplace_back(path);
    }
    RegCloseKey(games);
    return found;
}

}  // namespace

std::wstring program_of(HWND window) {
    const std::wstring full = path_of(window);
    return full.substr(full.find_last_of(L'\\') + 1);
}

bool game_of(HWND window) {
    const std::wstring path = path_of(window);
    if (path.empty()) return false;
    if (game_path(path, {}) || game_path(path, recorded_games())) return true;
    QUERY_USER_NOTIFICATION_STATE state{};
    return window == GetForegroundWindow() && SUCCEEDED(SHQueryUserNotificationState(&state)) && state == QUNS_RUNNING_D3D_FULL_SCREEN;
}

std::vector<HWND> open_windows() {
    std::vector<HWND> found;
    EnumWindows(collect, reinterpret_cast<LPARAM>(&found));
    return found;
}

void return_front(HWND leaving) {
    if (GetForegroundWindow() != leaving) return;
    // From the front to the back, with our own: the settings may be what lies under it.
    EnumWindows([](HWND window, LPARAM left) -> BOOL {
        constexpr LONG_PTR kPassing = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        if (window == reinterpret_cast<HWND>(left) || !IsWindowVisible(window) || IsIconic(window) || !IsWindowEnabled(window)) return TRUE;
        if (!GetWindowTextLengthW(window) || (GetWindowLongPtrW(window, GWL_EXSTYLE) & kPassing)) return TRUE;
        DWORD cloaked = 0;  // on another desktop, or an app that Windows has put to sleep
        if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) return TRUE;
        SetForegroundWindow(window);
        return FALSE;
    }, reinterpret_cast<LPARAM>(leaving));
}

std::vector<OpenProgram> open_programs() {
    std::vector<OpenProgram> found;
    for (const HWND window : open_windows()) {
        DWORD cloaked = 0;  // there, but not to be seen: a sleeping app
        if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) continue;
        std::wstring path = path_of(window);
        std::wstring name = path.substr(path.find_last_of(L'\\') + 1);
        // Parts of Windows that hold the windows of others.
        if (name.empty() || !lstrcmpiW(name.c_str(), L"ApplicationFrameHost.exe") || !lstrcmpiW(name.c_str(), L"TextInputHost.exe")) continue;
        if (std::any_of(found.begin(), found.end(), [&](const OpenProgram& one) { return !lstrcmpiW(one.file.c_str(), name.c_str()); })) continue;
        found.push_back({std::move(name), std::move(path)});
    }
    return found;
}

std::wstring program_name(const std::wstring& path) {
    DWORD unused = 0;
    std::vector<std::byte> data(GetFileVersionInfoSizeW(path.c_str(), &unused));
    if (data.empty() || !GetFileVersionInfoW(path.c_str(), 0, static_cast<DWORD>(data.size()), data.data())) return {};
    struct Language {
        WORD language, codepage;
    }* languages = nullptr;
    UINT size = 0;
    if (!VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&languages), &size)) return {};
    for (UINT i = 0; i < size / sizeof(Language); ++i) {
        wchar_t key[64];
        swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\FileDescription", languages[i].language, languages[i].codepage);
        wchar_t* text = nullptr;
        UINT length = 0;
        if (!VerQueryValueW(data.data(), key, reinterpret_cast<void**>(&text), &length) || !text) continue;
        std::wstring name(text);
        while (!name.empty() && iswspace(name.back())) name.pop_back();
        if (!name.empty()) return name;
    }
    return {};
}

HICON program_icon(const std::wstring& path, int size) {
    HICON icon = nullptr;
    return !path.empty() && SHDefExtractIconW(path.c_str(), 0, 0, &icon, nullptr, static_cast<UINT>(size)) == S_OK ? icon : nullptr;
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

bool watch_running(HWND of, HWND window, UINT message) {
    DWORD process = 0;
    GetWindowThreadProcessId(of, &process);
    if (!process) return false;
    if (g_running.contains(process)) return true;
    Running running;
    running.name = program_of(of);
    running.process = OpenProcess(SYNCHRONIZE, FALSE, process);
    if (!running.process) return false;
    g_running_window = window;
    g_running_message = message;
    if (!RegisterWaitForSingleObject(&running.wait, running.process, on_running_exit, reinterpret_cast<void*>(static_cast<ULONG_PTR>(process)),
                                     INFINITE, WT_EXECUTEONLYONCE)) {
        CloseHandle(running.process);
        return false;
    }
    g_running.emplace(process, std::move(running));
    return true;
}

void forget_running(DWORD process) {
    const auto found = g_running.find(process);
    if (found == g_running.end()) return;
    UnregisterWaitEx(found->second.wait, INVALID_HANDLE_VALUE);  // returns after a running callback
    CloseHandle(found->second.process);
    g_running.erase(found);
}

void forget_all_running() {
    while (!g_running.empty()) forget_running(g_running.begin()->first);
}

std::vector<std::wstring> running_programs() {
    std::vector<std::wstring> names;
    for (const auto& [process, running] : g_running) {
        if (std::find(names.begin(), names.end(), running.name) == names.end()) names.push_back(running.name);
    }
    return names;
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
