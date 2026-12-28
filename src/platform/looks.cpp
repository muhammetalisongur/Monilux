#include "platform/looks.h"

#include <shlobj.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdint>

#include "core/wallpaper_state.h"
#include "core/worker.h"
#include "platform/appearance.h"

using Microsoft::WRL::ComPtr;

namespace monilux {
namespace {

constexpr wchar_t kAccentKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent";
constexpr wchar_t kDesktopKey[] = L"Control Panel\\Desktop";
constexpr wchar_t kPointerKey[] = L"Control Panel\\Cursors";
constexpr wchar_t kAbsent[] = L"?";  // in a kept state: there was no such value; no path has this sign

std::wstring read_text(HKEY root, const wchar_t* key, const wchar_t* name) {
    DWORD size = 0;
    if (RegGetValueW(root, key, name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, nullptr, &size) != ERROR_SUCCESS) return {};
    std::wstring text(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(root, key, name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, text.data(), &size) != ERROR_SUCCESS) return {};
    return text.c_str();
}

std::wstring read_number(const wchar_t* key, const wchar_t* name) {
    DWORD value = 0, size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS ? std::to_wstring(value) : L"";
}

// An empty text: there was none.
void write_number(const wchar_t* key, const wchar_t* name, const std::wstring& text) {
    const DWORD value = std::wcstoul(text.c_str(), nullptr, 10);
    if (text.empty()) RegDeleteKeyValueW(HKEY_CURRENT_USER, key, name);
    else RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_DWORD, &value, sizeof(value));
}

void write_text(const wchar_t* key, const wchar_t* name, const std::wstring& text) {
    RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_SZ, text.c_str(), static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t)));
}

std::wstring expanded(const std::wstring& path) {
    wchar_t full[MAX_PATH * 2];
    const DWORD length = ExpandEnvironmentStringsW(path.c_str(), full, static_cast<DWORD>(std::size(full)));
    return length && length <= std::size(full) ? full : path;
}

std::wstring drawn_folder() {
    PWSTR place = nullptr;
    std::wstring folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &place))) folder = std::wstring(place) + L"\\Monilux\\Wallpapers";
    CoTaskMemFree(place);
    return folder;
}

// In a package Windows keeps such files in another place, where the desktop has to look for them.
std::wstring real_path(const std::wstring& path) {
    const HANDLE file = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    wchar_t full[MAX_PATH * 2];
    const DWORD length = GetFinalPathNameByHandleW(file, full, static_cast<DWORD>(std::size(full)), FILE_NAME_NORMALIZED);
    CloseHandle(file);
    if (!length || length >= std::size(full)) return path;
    const std::wstring found = full;
    return found.starts_with(L"\\\\?\\") ? found.substr(4) : found;
}

// Drawn a few lines at a time: the whole picture is never in memory.
bool draw_picture(const std::wstring& path, UINT width, UINT height, const auto& pixel) {
    const HRESULT started = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const auto draw = [&] {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        ComPtr<IPropertyBag2> options;
        WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) || FAILED(factory->CreateStream(&stream)) ||
            FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) ||
            FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) || FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
            FAILED(encoder->CreateNewFrame(&frame, &options)) || FAILED(frame->Initialize(options.Get())) || FAILED(frame->SetSize(width, height)) ||
            FAILED(frame->SetPixelFormat(&format)) || format != GUID_WICPixelFormat24bppBGR) return false;
        std::vector<std::uint8_t> line(width * 3);
        for (UINT y = 0; y < height; ++y) {
            for (UINT x = 0; x < width; ++x) {
                const unsigned colour = pixel(static_cast<float>(x) / width, static_cast<float>(y) / height);
                line[x * 3] = static_cast<std::uint8_t>(colour);
                line[x * 3 + 1] = static_cast<std::uint8_t>(colour >> 8);
                line[x * 3 + 2] = static_cast<std::uint8_t>(colour >> 16);
            }
            if (FAILED(frame->WritePixels(1, width * 3, width * 3, line.data()))) return false;
        }
        return SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    };
    const bool drawn = draw();
    if (SUCCEEDED(started)) CoUninitialize();
    return drawn;
}

void announce_colours() {
    DWORD_PTR result = 0;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"ImmersiveColorSet"), SMTO_ABORTIFHUNG, 2000, &result);
}

void add_schemes(HKEY root, const wchar_t* place, std::vector<PointerScheme>& schemes) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, place, 0, KEY_READ, &key) != ERROR_SUCCESS) return;
    for (DWORD i = 0;; ++i) {
        wchar_t name[256];
        DWORD length = static_cast<DWORD>(std::size(name));
        if (RegEnumValueW(key, i, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        PointerScheme scheme{name, pointer_files(read_text(root, place, name))};
        for (auto& file : scheme.files) file = expanded(file);
        const bool known = std::ranges::any_of(schemes, [&](const PointerScheme& other) { return other.name == scheme.name; });
        if (!known && !scheme.name.empty() && !scheme.files[0].empty()) schemes.push_back(std::move(scheme));
    }
    RegCloseKey(key);
}

}  // namespace

bool drawn_picture(const std::wstring& path) {
    // By the end of its folder: in a package the start is another one.
    return path.find(L"\\Monilux\\Wallpapers\\") != std::wstring::npos;
}

std::wstring picture_file(const std::wstring& choice) {
    const auto colour = chosen_colour(choice);
    const Blend* blend = chosen_blend(choice);
    if (!colour && !blend) return GetFileAttributesW(choice.c_str()) == INVALID_FILE_ATTRIBUTES ? L"" : choice;
    const std::wstring folder = drawn_folder();
    if (folder.empty()) return {};
    std::wstring name = choice;
    std::ranges::replace(name, L':', L'-');
    std::erase(name, L'#');
    const std::wstring path = folder + L"\\" + name + L".png";
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
        // Under another name until it is whole.
        const std::wstring part = path + L".part";
        const bool drawn = colour ? draw_picture(part, 320, 180, [&](float, float) { return *colour; })
                                  : draw_picture(part, 2560, 1440, [&](float across, float down) { return blend_pixel(*blend, across, down); });
        if (!drawn || !MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            DeleteFileW(part.c_str());
            return {};
        }
    }
    return real_path(path);
}

std::wstring accent_state() {
    std::uint8_t palette[32]{};
    DWORD size = sizeof(palette);
    std::wstring digits;
    if (RegGetValueW(HKEY_CURRENT_USER, kAccentKey, L"AccentPalette", RRF_RT_REG_BINARY, nullptr, palette, &size) == ERROR_SUCCESS && size == sizeof(palette)) {
        for (const std::uint8_t byte : palette) {
            digits += L"0123456789ABCDEF"[byte >> 4];
            digits += L"0123456789ABCDEF"[byte & 0xF];
        }
    }
    return joined({digits, read_number(kAccentKey, L"AccentColorMenu"), read_number(kAccentKey, L"StartColorMenu"), read_number(kDesktopKey, L"AutoColorization")});
}

// Only what Explorer keeps is written; Windows brings the window frames in line with it by itself.
void restore_accent(const std::wstring& state) {
    const auto parts = parted(state);
    if (parts.size() != 4) return;
    appearance_worker().post("accent", [parts] {
        if (parts[0].size() == 64) {
            std::uint8_t palette[32];
            for (int i = 0; i < 32; ++i) palette[i] = static_cast<std::uint8_t>(std::wcstoul(parts[0].substr(i * 2, 2).c_str(), nullptr, 16));
            RegSetKeyValueW(HKEY_CURRENT_USER, kAccentKey, L"AccentPalette", REG_BINARY, palette, sizeof(palette));
        }
        write_number(kDesktopKey, L"AutoColorization", parts[3]);
        write_number(kAccentKey, L"AccentColorMenu", parts[1]);
        write_number(kAccentKey, L"StartColorMenu", parts[2]);
        announce_colours();
    });
}

void set_accent(unsigned colour) {
    std::wstring digits;
    const auto palette = accent_palette(colour);
    for (const std::uint8_t byte : palette) {
        digits += L"0123456789ABCDEF"[byte >> 4];
        digits += L"0123456789ABCDEF"[byte & 0xF];
    }
    const auto number = [&](int shade) {
        return std::to_wstring(0xFF000000u | static_cast<unsigned>(palette[shade * 4 + 2]) << 16 | static_cast<unsigned>(palette[shade * 4 + 1]) << 8 | palette[shade * 4]);
    };
    // Taken from the wallpaper by Windows, it would not stay.
    const std::wstring automatic = read_number(kDesktopKey, L"AutoColorization");
    restore_accent(joined({digits, number(3), number(4), automatic.empty() ? L"" : L"0"}));
}

unsigned accent_of(const std::wstring& state) {
    const auto parts = parted(state);
    const unsigned long value = parts.size() == 4 && !parts[1].empty() ? std::wcstoul(parts[1].c_str(), nullptr, 10) : 0xFFD47800;
    return static_cast<unsigned>((value & 0xFF) << 16 | (value & 0xFF00) | (value >> 16 & 0xFF));
}

std::vector<PointerScheme> pointer_schemes() {
    std::vector<PointerScheme> schemes;
    add_schemes(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Control Panel\\Cursors\\Schemes", schemes);
    add_schemes(HKEY_CURRENT_USER, L"Control Panel\\Cursors\\Schemes", schemes);
    return schemes;
}

std::wstring pointer_state() {
    std::vector<std::wstring> parts{read_text(HKEY_CURRENT_USER, kPointerKey, nullptr)};
    for (const wchar_t* name : kPointerNames) {
        const bool known = RegGetValueW(HKEY_CURRENT_USER, kPointerKey, name, RRF_RT_ANY, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
        parts.push_back(known ? read_text(HKEY_CURRENT_USER, kPointerKey, name) : kAbsent);
    }
    return joined(parts);
}

PointerScheme parse_pointers(const std::wstring& state) {
    auto parts = parted(state);
    PointerScheme scheme{parts[0], {parts.begin() + 1, parts.end()}};
    scheme.files.resize(kPointers);
    return scheme;
}

void set_pointers(const PointerScheme& scheme) {
    if (scheme.files.size() != kPointers) return;
    appearance_worker().post("pointers", [scheme] {
        write_text(kPointerKey, nullptr, scheme.name);
        for (int i = 0; i < kPointers; ++i) {
            if (scheme.files[i] == kAbsent) RegDeleteKeyValueW(HKEY_CURRENT_USER, kPointerKey, kPointerNames[i]);
            else write_text(kPointerKey, kPointerNames[i], scheme.files[i]);
        }
        SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, SPIF_SENDCHANGE);
    });
}

HICON pointer_picture(const std::wstring& file) {
    return file.empty() ? nullptr : static_cast<HICON>(LoadImageW(nullptr, expanded(file).c_str(), IMAGE_CURSOR, 32, 32, LR_LOADFROMFILE));
}

}  // namespace monilux
