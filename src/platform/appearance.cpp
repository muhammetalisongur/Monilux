#include "platform/appearance.h"

#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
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
std::atomic<int> g_taskbar{-1};
}

// One, so that a second press never waits for the first; only the latest choice is written.
Worker& appearance_worker() {
    static Worker worker;
    return worker;
}

void set_light_theme(bool light, bool taskbar) {
    // Off the UI thread: the broadcast waits for every window, ours included.
    g_wanted = light;
    g_taskbar = taskbar;
    appearance_worker().post("theme", [light, taskbar] {
        const DWORD value = light;
        write_theme(L"SystemUsesLightTheme", taskbar);
        announce();
        // Without this pause the taskbars of the other monitors can stay in the old colour.
        Sleep(2000);
        write_theme(L"AppsUseLightTheme", value);
        int mine = light;
        g_wanted.compare_exchange_strong(mine, -1);
        int bar = taskbar;
        g_taskbar.compare_exchange_strong(bar, -1);
        announce();
    });
}

bool light_theme() {
    const int wanted = g_wanted;
    return wanted < 0 ? apps_are_light() : wanted != 0;
}

bool light_taskbar() {
    const int wanted = g_taskbar;
    return wanted < 0 ? taskbar_is_light() : wanted != 0;
}

namespace {
void set_layout(IDesktopWallpaper& desktop, int layout) {
    if (layout >= 0) desktop.SetPosition(static_cast<DESKTOP_WALLPAPER_POSITION>(layout));
}
}  // namespace

void set_wallpapers(const std::vector<std::pair<std::wstring, std::wstring>>& pictures, int layout) {
    const Com com;
    ComPtr<IDesktopWallpaper> desktop;
    if (pictures.empty() || FAILED(CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&desktop)))) return;
    set_layout(*desktop.Get(), layout);
    for (const auto& [monitor, file] : pictures) {
        if (GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES) desktop->SetWallpaper(monitor.empty() ? nullptr : monitor.c_str(), file.c_str());
    }
}

void set_wallpaper_slides(const std::wstring& folder, int minutes, bool shuffle, int layout) {
    const DWORD attributes = folder.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(folder.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) return;
    const Com com;
    ComPtr<IShellItem> item;
    ComPtr<IShellItemArray> items;
    ComPtr<IDesktopWallpaper> desktop;
    if (FAILED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&item))) ||
        FAILED(SHCreateShellItemArrayFromShellItem(item.Get(), IID_PPV_ARGS(&items))) ||
        FAILED(CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&desktop)))) return;
    set_layout(*desktop.Get(), layout);
    if (SUCCEEDED(desktop->SetSlideshow(items.Get()))) {
        desktop->SetSlideshowOptions(shuffle ? DSO_SHUFFLEIMAGES : static_cast<DESKTOP_SLIDESHOW_OPTIONS>(0), minutes * 60'000u);
    }
}

std::optional<Wallpaper> current_wallpaper() {
    const Com com;
    ComPtr<IDesktopWallpaper> desktop;
    if (FAILED(CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&desktop)))) return std::nullopt;
    const auto taken = [](PWSTR text) {
        const std::wstring copy = text ? std::wstring(text) : std::wstring();
        CoTaskMemFree(text);
        return copy;
    };
    Wallpaper found;
    COLORREF behind = 0;
    if (SUCCEEDED(desktop->GetBackgroundColor(&behind))) found.colour = GetRValue(behind) << 16 | GetGValue(behind) << 8 | GetBValue(behind);
    DESKTOP_WALLPAPER_POSITION layout{};
    if (SUCCEEDED(desktop->GetPosition(&layout))) found.layout = layout;
    DESKTOP_SLIDESHOW_STATE state{};
    ComPtr<IShellItemArray> items;
    ComPtr<IShellItem> first;
    PWSTR text = nullptr;
    if (SUCCEEDED(desktop->GetStatus(&state)) && state & DSS_SLIDESHOW && SUCCEEDED(desktop->GetSlideshow(&items)) &&
        SUCCEEDED(items->GetItemAt(0, &first)) && SUCCEEDED(first->GetDisplayName(SIGDN_FILESYSPATH, &text))) {
        std::wstring place = taken(text);
        const DWORD attributes = GetFileAttributesW(place.c_str());
        // Single pictures were chosen: their folder is as near as it gets.
        if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY)) place = place.substr(0, place.find_last_of(L'\\'));
        DESKTOP_SLIDESHOW_OPTIONS options{};
        UINT tick = 0;
        if (SUCCEEDED(desktop->GetSlideshowOptions(&options, &tick))) {
            found.minutes = std::max(1, static_cast<int>(tick / 60'000));
            found.shuffle = (options & DSO_SHUFFLEIMAGES) != 0;
        }
        found.folder = place;
        if (!place.empty()) return found;
    }
    UINT count = 0;
    if (FAILED(desktop->GetMonitorDevicePathCount(&count))) return std::nullopt;
    for (UINT i = 0; i < count; ++i) {
        RECT area{};
        if (FAILED(desktop->GetMonitorDevicePathAt(i, &text))) continue;
        const std::wstring monitor = taken(text);
        if (desktop->GetMonitorRECT(monitor.c_str(), &area) != S_OK) continue;  // not connected now
        if (FAILED(desktop->GetWallpaper(monitor.c_str(), &text))) continue;
        const std::wstring file = taken(text);
        if (!file.empty()) found.pictures.emplace_back(monitor, file);
    }
    const bool same = std::ranges::all_of(found.pictures, [&](const auto& picture) { return picture.second == found.pictures.front().second; });
    if (same && !found.pictures.empty()) found.pictures = {{L"", found.pictures.front().second}};
    return found;
}

void set_wallpaper_colour(unsigned colour) {
    const Com com;
    ComPtr<IDesktopWallpaper> desktop;
    if (FAILED(CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&desktop)))) return;
    desktop->SetBackgroundColor(RGB(colour >> 16 & 0xFF, colour >> 8 & 0xFF, colour & 0xFF));
    wchar_t none[] = L"";
    SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, none, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}

void restore_wallpaper(const Wallpaper& wallpaper) {
    if (!wallpaper.folder.empty()) return set_wallpaper_slides(wallpaper.folder, wallpaper.minutes, wallpaper.shuffle, wallpaper.layout);
    const Com com;
    ComPtr<IDesktopWallpaper> desktop;
    if (FAILED(CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&desktop)))) return;
    set_layout(*desktop.Get(), wallpaper.layout);
    if (wallpaper.pictures.empty()) return set_wallpaper_colour(wallpaper.colour);
    desktop->SetBackgroundColor(RGB(wallpaper.colour >> 16 & 0xFF, wallpaper.colour >> 8 & 0xFF, wallpaper.colour & 0xFF));
    set_wallpapers(wallpaper.pictures, -1);
}

namespace {
constexpr int kWidth = 160, kHeight = 90;  // of a preview

// Cuts the corners round and makes an icon of it.
HICON preview_icon(HBITMAP view, std::uint32_t* pixels, int width = kWidth, int height = kHeight, float corner = 24) {
    const float round = std::min(width * 0.075f, corner);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const float dx = std::max({round - x - 0.5f, x + 0.5f - (width - round), 0.0f}), dy = std::max({round - y - 0.5f, y + 0.5f - (height - round), 0.0f});
            const float inside = std::clamp(round - std::sqrt(dx * dx + dy * dy) + 0.5f, 0.0f, 1.0f);
            std::uint32_t& pixel = pixels[y * width + x];
            pixel = (pixel & 0xFFFFFF) | static_cast<std::uint32_t>(inside * 255) << 24;
        }
    }
    const HBITMAP mask = CreateBitmap(width, height, 1, 1, nullptr);
    ICONINFO parts{TRUE, 0, 0, mask, view};
    const HICON icon = CreateIconIndirect(&parts);
    DeleteObject(mask);
    return icon;
}

HBITMAP preview_bitmap(std::uint32_t*& pixels, int width = kWidth, int height = kHeight) {
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(info.bmiHeader), width, -height, 1, 32, BI_RGB};
    return CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
}
}  // namespace

HICON drawn_preview(const std::function<unsigned(float across, float down)>& pixel, int width, int height, float round) {
    std::uint32_t* pixels = nullptr;
    const HBITMAP view = preview_bitmap(pixels, width, height);
    if (!view) return nullptr;
    for (int i = 0; i < width * height; ++i) pixels[i] = pixel(static_cast<float>(i % width) / width, static_cast<float>(i / width) / height);
    const HICON icon = preview_icon(view, pixels, width, height, round);
    DeleteObject(view);
    return icon;
}

std::vector<std::wstring> windows_pictures() {
    std::vector<std::wstring> found;
    wchar_t windows[MAX_PATH];
    if (!GetWindowsDirectoryW(windows, MAX_PATH)) return found;
    const std::wstring root = std::wstring(windows) + L"\\Web\\Wallpaper\\";
    const auto each = [](const std::wstring& pattern, const auto& take) {
        WIN32_FIND_DATAW entry{};
        const HANDLE search = FindFirstFileW(pattern.c_str(), &entry);
        if (search == INVALID_HANDLE_VALUE) return;
        do {
            if (entry.cFileName[0] != L'.') take(entry);
        } while (FindNextFileW(search, &entry));
        FindClose(search);
    };
    each(root + L"*", [&](const WIN32_FIND_DATAW& folder) {
        if (!(folder.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return;
        const std::wstring place = root + folder.cFileName + L"\\";
        each(place + L"*.jpg", [&](const WIN32_FIND_DATAW& picture) { found.push_back(place + picture.cFileName); });
    });
    const auto rank = [&](const std::wstring& path) { return path == windows_wallpaper(true) ? 0 : path == windows_wallpaper(false) ? 1 : 2; };
    std::ranges::stable_sort(found, [&](const std::wstring& a, const std::wstring& b) { return rank(a) < rank(b); });
    return found;
}

HICON picture_preview(const std::wstring& path) {
    std::wstring file = path;
    const DWORD attributes = path.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) return nullptr;
    if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        file.clear();
        for (const wchar_t* kind : {L"\\*.jpg", L"\\*.jpeg", L"\\*.png", L"\\*.bmp"}) {
            WIN32_FIND_DATAW found{};
            const HANDLE search = FindFirstFileW((path + kind).c_str(), &found);
            if (search == INVALID_HANDLE_VALUE) continue;
            FindClose(search);
            file = path + L"\\" + found.cFileName;
            break;
        }
        if (file.empty()) return nullptr;
    }
    const Com com;
    ComPtr<IShellItemImageFactory> source;
    HBITMAP whole = nullptr;
    if (FAILED(SHCreateItemFromParsingName(file.c_str(), nullptr, IID_PPV_ARGS(&source))) ||
        FAILED(source->GetImage({256, 256}, SIIGBF_THUMBNAILONLY, &whole))) return nullptr;
    BITMAP size{};
    GetObjectW(whole, sizeof(size), &size);
    // Its middle, in the shape of a screen.
    const int across = std::min<int>(size.bmWidth, size.bmHeight * kWidth / kHeight), down = std::min<int>(size.bmHeight, size.bmWidth * kHeight / kWidth);
    std::uint32_t* pixels = nullptr;
    const HBITMAP view = preview_bitmap(pixels);
    HICON icon = nullptr;
    if (view) {
        const HDC from = CreateCompatibleDC(nullptr), to = CreateCompatibleDC(nullptr);
        const HGDIOBJ old_from = SelectObject(from, whole), old_to = SelectObject(to, view);
        SetStretchBltMode(to, HALFTONE);
        SetBrushOrgEx(to, 0, 0, nullptr);
        StretchBlt(to, 0, 0, kWidth, kHeight, from, (size.bmWidth - across) / 2, (size.bmHeight - down) / 2, across, down, SRCCOPY);
        GdiFlush();
        SelectObject(from, old_from);
        SelectObject(to, old_to);
        DeleteDC(from);
        DeleteDC(to);
        icon = preview_icon(view, pixels);
        DeleteObject(view);
    }
    DeleteObject(whole);
    return icon;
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
