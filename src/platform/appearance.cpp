#include "platform/appearance.h"

#include <shobjidl.h>
#include <wrl/client.h>

#include <atomic>
#include <chrono>
#include <vector>

#include "core/night_light.h"
#include "core/worker.h"
#include "platform/system.h"

using Microsoft::WRL::ComPtr;

namespace monilux {
namespace {

constexpr wchar_t kNightKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\CloudStore\\Store\\DefaultAccount\\Current\\"
    L"default$windows.data.bluelightreduction.bluelightreductionstate\\windows.data.bluelightreduction.bluelightreductionstate";
constexpr wchar_t kStrengthKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\CloudStore\\Store\\DefaultAccount\\Current\\"
    L"default$windows.data.bluelightreduction.settings\\windows.data.bluelightreduction.settings";
constexpr wchar_t kThemeKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";

std::vector<std::uint8_t> read_blob(const wchar_t* key) {
    DWORD size = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, key, L"Data", RRF_RT_REG_BINARY, nullptr, nullptr, &size) != ERROR_SUCCESS) return {};
    std::vector<std::uint8_t> blob(size);
    if (RegGetValueW(HKEY_CURRENT_USER, key, L"Data", RRF_RT_REG_BINARY, nullptr, blob.data(), &size) != ERROR_SUCCESS) return {};
    blob.resize(size);
    return blob;
}

bool write_blob(const wchar_t* key, const std::vector<std::uint8_t>& blob) {
    return RegSetKeyValueW(HKEY_CURRENT_USER, key, L"Data", REG_BINARY, blob.data(), static_cast<DWORD>(blob.size())) == ERROR_SUCCESS;
}

std::uint64_t unix_now() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(now).count());
}

void write_theme(const wchar_t* name, DWORD value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, kThemeKey, name, REG_DWORD, &value, sizeof(value));
}

void announce() {
    DWORD_PTR result = 0;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"ImmersiveColorSet"),
                        SMTO_ABORTIFHUNG, 2000, &result);
}

// The dialogs and the wallpaper service are COM objects used on the UI thread.
struct Com {
    HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    ~Com() {
        if (SUCCEEDED(result)) CoUninitialize();
    }
};

}  // namespace

std::optional<bool> night_light() { return night_light_on(read_blob(kNightKey)); }

bool set_night_light(bool on) {
    const auto blob = read_blob(kNightKey);
    const auto state = night_light_on(blob);
    if (!state) return false;
    if (*state == on) return true;
    FILETIME time{};
    GetSystemTimeAsFileTime(&time);
    const auto changed = with_night_light(blob, on, unix_now(),
                                          static_cast<std::uint64_t>(time.dwHighDateTime) << 32 | time.dwLowDateTime);
    return changed && write_blob(kNightKey, *changed);
}

std::optional<int> night_light_strength() { return night_strength(read_blob(kStrengthKey)); }

bool set_night_light_strength(int percent) {
    const auto blob = read_blob(kStrengthKey);
    if (night_strength(blob) == percent) return true;
    const auto changed = with_night_strength(blob, percent, unix_now());
    return changed && write_blob(kStrengthKey, *changed);
}

namespace {
std::atomic<int> g_wanted{-1};  // the theme on its way to Windows, -1 when none
}

void set_light_theme(bool light) {
    // Off the UI thread: the broadcast waits for every window, ours included. One worker, so
    // that a second press never waits for the first; only the latest choice is written.
    static Worker worker;
    g_wanted = light;
    worker.post("theme", [light] {
        const DWORD value = light;
        write_theme(L"SystemUsesLightTheme", value);
        announce();
        // Without this pause the taskbars of the other monitors can stay in the old colour.
        Sleep(2000);
        write_theme(L"AppsUseLightTheme", value);
        int mine = light;
        g_wanted.compare_exchange_strong(mine, -1);
        announce();
    });
}

bool light_theme() {
    const int wanted = g_wanted;
    return wanted < 0 ? apps_are_light() : wanted != 0;
}
void set_wallpaper(const std::wstring& path) {
    if (path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    const Com com;
    ComPtr<IDesktopWallpaper> desktop;
    if (SUCCEEDED(CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&desktop)))) {
        desktop->SetWallpaper(nullptr, path.c_str());
    }
}

void set_wallpaper_slides(const std::wstring& folder, int minutes, bool shuffle) {
    const DWORD attributes = folder.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(folder.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) return;
    const Com com;
    ComPtr<IShellItem> item;
    ComPtr<IShellItemArray> items;
    ComPtr<IDesktopWallpaper> desktop;
    if (FAILED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&item))) ||
        FAILED(SHCreateShellItemArrayFromShellItem(item.Get(), IID_PPV_ARGS(&items))) ||
        FAILED(CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&desktop)))) return;
    if (SUCCEEDED(desktop->SetSlideshow(items.Get()))) {
        desktop->SetSlideshowOptions(shuffle ? DSO_SHUFFLEIMAGES : static_cast<DESKTOP_SLIDESHOW_OPTIONS>(0), minutes * 60'000u);
    }
}

std::wstring windows_wallpaper(bool light) {
    wchar_t folder[MAX_PATH];
    if (!GetWindowsDirectoryW(folder, MAX_PATH)) return {};
    return std::wstring(folder) + (light ? L"\\Web\\Wallpaper\\Windows\\img0.jpg" : L"\\Web\\Wallpaper\\Windows\\img19.jpg");
}

namespace {
std::wstring choose(HWND owner, bool folder) {
    const Com com;
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dialog)))) return {};
    const COMDLG_FILTERSPEC pictures{L"*.jpg;*.jpeg;*.png;*.bmp", L"*.jpg;*.jpeg;*.png;*.bmp"};
    if (folder) dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    else dialog->SetFileTypes(1, &pictures);
    if (FAILED(dialog->Show(owner))) return {};
    ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    if (FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) return {};
    std::wstring result = path;
    CoTaskMemFree(path);
    return result;
}
}  // namespace

std::wstring choose_picture(HWND owner) { return choose(owner, false); }
std::wstring choose_folder(HWND owner) { return choose(owner, true); }

}  // namespace monilux
