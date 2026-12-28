#include "platform/system.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <mmsystem.h>
#include <powrprof.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <utility>

#include "core/clock_schedule.h"
#include "platform/links.h"
#include "platform/package.h"

namespace monilux {
namespace {

std::filesystem::path settings_folder() {
    PWSTR roaming = nullptr;
    std::filesystem::path folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming))) {
        folder = std::filesystem::path(roaming) / L"Monilux";
    }
    CoTaskMemFree(roaming);
    return folder;
}

std::wstring time_format() {
    wchar_t format[80]{};
    return GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SSHORTTIME, format, 80) ? format : L"HH:mm";
}

std::wstring show_time(int minute, const std::wstring& format) {
    SYSTEMTIME time{};
    time.wHour = static_cast<WORD>(minute / 60 % 24);
    time.wMinute = static_cast<WORD>(minute % 60);
    wchar_t text[80]{};
    if (GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &time, format.c_str(), text, 80)) return text;
    const std::string plain = format_time(minute);
    return {plain.begin(), plain.end()};
}

bool personalize_flag(const wchar_t* name) {
    DWORD value = 0, size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", name,
                        RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS && value != 0;
}

}  // namespace

std::wstring clock_text(int minute) { return show_time(minute, time_format()); }
bool clock_has_halves() { return twelve_hours(time_format()); }

std::wstring half_text(bool afternoon) {
    wchar_t text[16]{};
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, afternoon ? LOCALE_S2359 : LOCALE_S1159, text, 16);
    return *text ? text : afternoon ? L"PM" : L"AM";  // some languages have no word of their own
}

// GetVersionEx answers with what the manifest names; this is the real one. Zeros when unknown.
static OSVERSIONINFOW real_version() {
    using Get = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW version{sizeof(version)};
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    const auto get = ntdll ? reinterpret_cast<Get>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion"))) : nullptr;
    if (!get || get(&version) != 0) return {};
    return version;
}

std::string windows_version() {
    const OSVERSIONINFOW version = real_version();
    if (!version.dwMajorVersion) return "unknown";
    return std::to_string(version.dwMajorVersion) + "." + std::to_string(version.dwMinorVersion) + "." + std::to_string(version.dwBuildNumber);
}

Settings load_settings() {
    const auto file = settings_folder() / L"settings.ini";
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    in.close();
    if (auto parsed = Settings::parse(text)) return *parsed;
    std::error_code ignored;
    std::filesystem::rename(file, file.parent_path() / L"settings.bad.ini", ignored);
    return {};
}

bool save_settings(const Settings& settings) {
    const auto folder = settings_folder();
    if (folder.empty()) return false;
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    const auto temporary = folder / L"settings.tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << settings.serialize();
        if (!out.flush()) return false;
    }
    return MoveFileExW(temporary.c_str(), (folder / L"settings.ini").c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
}

bool backup_settings() {
    const auto folder = settings_folder();
    return CopyFileW((folder / L"settings.ini").c_str(), (folder / L"settings.bak.ini").c_str(), FALSE) != FALSE;
}

// The table of atoms belongs to the session, not to the program that adds to it.
bool session_mark(const std::wstring& name) { return GlobalFindAtomW((L"Monilux." + name).c_str()) != 0; }

void set_session_mark(const std::wstring& name, bool on) {
    const ATOM found = GlobalFindAtomW((L"Monilux." + name).c_str());
    if (on && !found) GlobalAddAtomW((L"Monilux." + name).c_str());
    if (!on && found) GlobalDeleteAtom(found);
}

std::optional<Settings> load_backup() {
    std::ifstream in(settings_folder() / L"settings.bak.ini", std::ios::binary);
    if (!in) return std::nullopt;
    return Settings::parse(std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()});
}

unsigned long long idle_milliseconds() {
    LASTINPUTINFO last{sizeof(last)};
    return GetLastInputInfo(&last) ? GetTickCount() - last.dwTime : 0;  // both wrap alike
}

bool display_in_use() {
    ULONG state = 0;
    return CallNtPowerInformation(SystemExecutionState, nullptr, 0, &state, sizeof(state)) == 0 && (state & ES_DISPLAY_REQUIRED) != 0;
}

bool sleeps_with_its_screens() {
    SYSTEM_POWER_CAPABILITIES able{};
    return GetPwrCapabilities(&able) && able.AoAc;
}

void keep_display_on(bool on) {
    SetThreadExecutionState(ES_CONTINUOUS | (on ? ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : 0u));
}

void keep_display_on_once() { SetThreadExecutionState(ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED); }

void watch_display_power(bool on, HWND window) {
    static HPOWERNOTIFY watching[2]{};
    if (on == (watching[0] != nullptr)) return;
    const GUID* what[] = {&GUID_CONSOLE_DISPLAY_STATE, &GUID_VIDEO_POWERDOWN_TIMEOUT};
    for (int i = 0; i < 2; ++i) {
        if (on) watching[i] = RegisterPowerSettingNotification(window, what[i], DEVICE_NOTIFY_WINDOW_HANDLE);
        else if (watching[i]) UnregisterPowerSettingNotification(std::exchange(watching[i], nullptr));
    }
}

DisplayPower read_display_power(LPARAM broadcast) {
    const auto* news = reinterpret_cast<const POWERBROADCAST_SETTING*>(broadcast);
    DisplayPower result;
    if (!news || news->DataLength < sizeof(DWORD)) return result;
    DWORD value = 0;
    memcpy(&value, news->Data, sizeof(value));
    if (news->PowerSetting == GUID_CONSOLE_DISPLAY_STATE) result.on = value != 0;
    if (news->PowerSetting == GUID_VIDEO_POWERDOWN_TIMEOUT) result.timeout = value;
    return result;
}

void set_dark_menus(bool dark) {
    if (real_version().dwBuildNumber < 18362) return;
    static const HMODULE uxtheme = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!uxtheme) return;
    // Exported without a name: SetPreferredAppMode and FlushMenuThemes.
    using SetMode = int(WINAPI*)(int);
    using Flush = void(WINAPI*)();
    static const auto set_mode = reinterpret_cast<SetMode>(reinterpret_cast<void*>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(135))));
    static const auto flush = reinterpret_cast<Flush>(reinterpret_cast<void*>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(136))));
    if (!set_mode || !flush) return;
    constexpr int kForceDark = 2, kForceLight = 3;
    set_mode(dark ? kForceDark : kForceLight);
    flush();
}

bool taskbar_is_light() { return personalize_flag(L"SystemUsesLightTheme"); }
bool apps_are_light() { return personalize_flag(L"AppsUseLightTheme"); }

}  // namespace monilux

namespace monilux {
namespace {
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
}

bool autostart_enabled() {
    if (is_packaged()) return startup_task_enabled();
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, L"Monilux", RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}

void set_autostart(bool enabled) {
    if (is_packaged()) {
        // Turned off in Windows, it can only be turned on again there.
        if (!set_startup_task(enabled) && enabled) open_link(L"ms-settings:startupapps");
        return;
    }
    if (!enabled) {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, L"Monilux");
        return;
    }
    wchar_t path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!length || length == ARRAYSIZE(path)) return;
    const std::wstring command = L"\"" + std::wstring(path) + L"\"";
    RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, L"Monilux", REG_SZ, command.c_str(),
                    static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
}

bool play_sound(const std::string& name) {
    if (name.empty()) return PlaySoundW(L"Notification.Default", nullptr, SND_ALIAS | SND_ASYNC | SND_NODEFAULT) != FALSE;
    if (name.find_first_of("\\/:") != std::string::npos) return false;  // a name, not a place
    wchar_t windows[MAX_PATH];
    const UINT length = GetWindowsDirectoryW(windows, MAX_PATH);
    if (!length || length >= MAX_PATH) return false;
    const std::wstring path = std::wstring(windows, length) + L"\\Media\\" + std::wstring(name.begin(), name.end()) + L".wav";
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    return PlaySoundW(path.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT) != FALSE;
}

bool full_screen_in_front() {
    QUERY_USER_NOTIFICATION_STATE state{};
    if (FAILED(SHQueryUserNotificationState(&state))) return false;
    return state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE;
}

}  // namespace monilux
