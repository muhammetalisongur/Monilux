#include "platform/looks.h"

#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdint>

#include "core/scenes.h"
#include "core/wallpaper_state.h"
#include "core/worker.h"
#include "platform/appearance.h"
#include "platform/package.h"

using Microsoft::WRL::ComPtr;

namespace monilux {
namespace {

constexpr wchar_t kAccentKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent";
constexpr wchar_t kDesktopKey[] = L"Control Panel\\Desktop";
constexpr wchar_t kFrameKey[] = L"Software\\Microsoft\\Windows\\DWM";
constexpr wchar_t kPersonalKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
constexpr wchar_t kPrevalence[] = L"ColorPrevalence";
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

// Of these a package gets a copy of its own, which Windows never reads.
bool apart(const wchar_t* key) { return key == kDesktopKey || key == kFrameKey || key == kPointerKey; }

void write_value(const wchar_t* key, const wchar_t* name, DWORD type, const void* data, DWORD size) {
    if (apart(key)) write_user_value(key, name, type, data, size);
    else RegSetKeyValueW(HKEY_CURRENT_USER, key, name, type, data, size);
}

void delete_value(const wchar_t* key, const wchar_t* name) {
    if (apart(key)) delete_user_value(key, name);
    else RegDeleteKeyValueW(HKEY_CURRENT_USER, key, name);
}

// An empty text: there was none.
void write_number(const wchar_t* key, const wchar_t* name, const std::wstring& text) {
    const DWORD value = std::wcstoul(text.c_str(), nullptr, 10);
    if (text.empty()) delete_value(key, name);
    else write_value(key, name, REG_DWORD, &value, sizeof(value));
}

void write_text(const wchar_t* key, const wchar_t* name, const std::wstring& text) {
    write_value(key, name, REG_SZ, text.c_str(), static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t)));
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

// Drawn a line at a time: the whole picture is never in memory. `fill` gets the number and the bytes of each, blue first.
bool write_picture(const std::wstring& path, UINT width, UINT height, const auto& fill) {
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
            fill(y, line);
            if (FAILED(frame->WritePixels(1, width * 3, width * 3, line.data()))) return false;
        }
        return SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    };
    const bool drawn = draw();
    if (SUCCEEDED(started)) CoUninitialize();
    return drawn;
}

bool draw_picture(const std::wstring& path, UINT width, UINT height, const auto& pixel) {
    return write_picture(path, width, height, [&](UINT y, std::vector<std::uint8_t>& line) {
        for (UINT x = 0; x < width; ++x) {
            const unsigned colour = pixel(static_cast<float>(x) / width, static_cast<float>(y) / height);
            line[x * 3] = static_cast<std::uint8_t>(colour);
            line[x * 3 + 1] = static_cast<std::uint8_t>(colour >> 8);
            line[x * 3 + 2] = static_cast<std::uint8_t>(colour >> 16);
        }
    });
}

// How a camera was held, as the picture tells.
WICBitmapTransformOptions turn_of(IWICBitmapFrameDecode& frame) {
    ComPtr<IWICMetadataQueryReader> reader;
    PROPVARIANT value{};
    unsigned turn = 1;
    if (SUCCEEDED(frame.GetMetadataQueryReader(&reader)) && SUCCEEDED(reader->GetMetadataByName(L"System.Photo.Orientation", &value)) && value.vt == VT_UI2) turn = value.uiVal;
    PropVariantClear(&value);
    switch (turn) {
    case 2: return WICBitmapTransformFlipHorizontal;
    case 3: return WICBitmapTransformRotate180;
    case 4: return WICBitmapTransformFlipVertical;
    case 5: return static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate270 | WICBitmapTransformFlipHorizontal);
    case 6: return WICBitmapTransformRotate90;
    case 7: return static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate90 | WICBitmapTransformFlipHorizontal);
    case 8: return WICBitmapTransformRotate270;
    default: return WICBitmapTransformRotate0;
    }
}

// Puts the picture on a screen of that size. Only what is seen of it is taken into memory.
bool lay_picture(const std::wstring& file, const std::wstring& path, int layout, int width, int height, COLORREF behind) {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) || FAILED(decoder->GetFrame(0, &frame))) return false;
    ComPtr<IWICBitmapSource> source = frame;
    if (const auto turn = turn_of(*frame.Get()); turn != WICBitmapTransformRotate0) {
        ComPtr<IWICBitmap> whole;  // turning asks for the lines out of order
        ComPtr<IWICBitmapFlipRotator> turned;
        if (FAILED(factory->CreateBitmapFromSource(source.Get(), WICBitmapCacheOnLoad, &whole)) || FAILED(factory->CreateBitmapFlipRotator(&turned)) ||
            FAILED(turned->Initialize(whole.Get(), turn))) return false;
        source = turned;
    }
    UINT own_width = 0, own_height = 0;
    if (FAILED(source->GetSize(&own_width, &own_height))) return false;
    const Placement place = placed_picture(layout, static_cast<int>(own_width), static_cast<int>(own_height), width, height);
    if (place.width <= 0) return false;
    if (place.width != static_cast<int>(own_width) || place.height != static_cast<int>(own_height)) {
        ComPtr<IWICBitmapScaler> scaler;
        if (FAILED(factory->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(source.Get(), place.width, place.height, WICBitmapInterpolationModeFant))) return false;
        source = scaler;
    }
    const WICRect seen{std::max(0, -place.x), std::max(0, -place.y), std::min(place.width, width), std::min(place.height, height)};
    ComPtr<IWICBitmapClipper> clipper;
    ComPtr<IWICFormatConverter> plain;
    ComPtr<IWICBitmap> kept;
    if (FAILED(factory->CreateBitmapClipper(&clipper)) || FAILED(clipper->Initialize(source.Get(), &seen)) || FAILED(factory->CreateFormatConverter(&plain)) ||
        FAILED(plain->Initialize(clipper.Get(), GUID_WICPixelFormat24bppBGR, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) ||
        FAILED(factory->CreateBitmapFromSource(plain.Get(), WICBitmapCacheOnLoad, &kept))) return false;
    const int left = std::max(0, place.x), top = std::max(0, place.y);
    std::vector<std::uint8_t> part(static_cast<std::size_t>(seen.Width) * 3);
    bool read = true;
    const bool written = write_picture(path, width, height, [&](UINT y, std::vector<std::uint8_t>& line) {
        int from = static_cast<int>(y) - top;
        if (layout == kLayoutTile) from %= seen.Height;
        const bool beside = from < 0 || from >= seen.Height;
        if (!beside) {
            const WICRect row{0, from, seen.Width, 1};
            read = SUCCEEDED(kept->CopyPixels(&row, static_cast<UINT>(part.size()), static_cast<UINT>(part.size()), part.data())) && read;
        }
        for (int x = 0; x < width; ++x) {
            int column = x - left;
            if (layout == kLayoutTile) column %= seen.Width;
            std::uint8_t* to = &line[static_cast<std::size_t>(x) * 3];
            if (!beside && column >= 0 && column < seen.Width) {
                std::copy_n(&part[static_cast<std::size_t>(column) * 3], 3, to);
            } else {
                to[0] = GetBValue(behind);
                to[1] = GetGValue(behind);
                to[2] = GetRValue(behind);
            }
        }
    });
    return written && read;
}

std::wstring hash_text(const std::wstring& text) {
    std::uint64_t mark = 14695981039346656037ull;
    for (const wchar_t letter : text) mark = (mark ^ letter) * 1099511628211ull;
    wchar_t digits[17];
    swprintf_s(digits, L"%016llx", mark);
    return digits;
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
    const Scene* scene = chosen_scene(choice);
    if (!colour && !blend && !scene) return GetFileAttributesW(choice.c_str()) == INVALID_FILE_ATTRIBUTES ? L"" : choice;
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
        const bool drawn = colour  ? draw_picture(part, 320, 180, [&](float, float) { return *colour; })
                           : scene ? draw_picture(part, 2560, 1440, [painting = Painting(*scene, 2560)](float across, float down) { return painting.at(across, down); })
                                   : draw_picture(part, 2560, 1440, [&](float across, float down) { return blend_pixel(*blend, across, down); });
        if (!drawn || !MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            DeleteFileW(part.c_str());
            return {};
        }
    }
    return real_path(path);
}

std::wstring laid_picture(const std::wstring& file, int layout, const std::wstring& monitor, const std::wstring& place) {
    const std::wstring folder = drawn_folder();
    WIN32_FILE_ATTRIBUTE_DATA about{};
    if (folder.empty() || !GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &about)) return file;
    const HRESULT started = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const std::wstring made = [&]() -> std::wstring {
        ComPtr<IDesktopWallpaper> desktop;
        RECT area{};
        COLORREF behind = 0;
        if (FAILED(CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&desktop))) || desktop->GetMonitorRECT(monitor.c_str(), &area) != S_OK) return {};
        desktop->GetBackgroundColor(&behind);
        const int width = area.right - area.left, height = area.bottom - area.top;
        if (width <= 0 || height <= 0) return {};
        const std::wstring start = L"laid-" + hash_text(monitor + L"|" + place) + L"-";
        const std::wstring name = start + hash_text(joined({file, std::to_wstring(about.ftLastWriteTime.dwHighDateTime), std::to_wstring(about.ftLastWriteTime.dwLowDateTime),
                                                            std::to_wstring(layout), std::to_wstring(width), std::to_wstring(height), std::to_wstring(behind)})) + L".png";
        const std::wstring path = folder + L"\\" + name;
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return path;
        SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
        const std::wstring part = path + L".part";
        if (!lay_picture(file, part, layout, width, height, behind) || !MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            DeleteFileW(part.c_str());
            return {};
        }
        WIN32_FIND_DATAW found{};
        if (const HANDLE search = FindFirstFileW((folder + L"\\" + start + L"*").c_str(), &found); search != INVALID_HANDLE_VALUE) {
            do {
                if (name != found.cFileName) DeleteFileW((folder + L"\\" + found.cFileName).c_str());
            } while (FindNextFileW(search, &found));
            FindClose(search);
        }
        return path;
    }();
    if (SUCCEEDED(started)) CoUninitialize();
    return made.empty() ? file : real_path(made);
}

std::wstring screen_sizes() {
    std::wstring sizes;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR, HDC, LPRECT area, LPARAM into) -> BOOL {
        *reinterpret_cast<std::wstring*>(into) += std::to_wstring(area->right - area->left) + L"x" + std::to_wstring(area->bottom - area->top) + L";";
        return TRUE;
    }, reinterpret_cast<LPARAM>(&sizes));
    return sizes;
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
    return joined({digits, read_number(kAccentKey, L"AccentColorMenu"), read_number(kAccentKey, L"StartColorMenu"), read_number(kDesktopKey, L"AutoColorization"),
                   read_number(kPersonalKey, kPrevalence), read_number(kFrameKey, kPrevalence)});
}

AccentPlaces accent_places(const std::wstring& state) {
    const auto parts = parted(state);
    return {parts.size() > 4 && parts[4] == L"1", parts.size() > 5 && parts[5] == L"1"};
}

std::wstring with_places(const std::wstring& state, AccentPlaces places) {
    auto parts = parted(state);
    parts.resize(6);
    parts[4] = places.taskbar ? L"1" : L"0";
    parts[5] = places.titles ? L"1" : L"0";
    return joined(parts);
}

// Only what Explorer keeps is written; Windows brings the window frames in line with it by itself.
void restore_accent(const std::wstring& state) {
    const auto parts = parted(state);
    if (parts.size() < 4) return;
    appearance_worker().post("accent", [parts] {
        if (parts[0].size() == 64) {
            std::uint8_t palette[32];
            for (int i = 0; i < 32; ++i) palette[i] = static_cast<std::uint8_t>(std::wcstoul(parts[0].substr(i * 2, 2).c_str(), nullptr, 16));
            RegSetKeyValueW(HKEY_CURRENT_USER, kAccentKey, L"AccentPalette", REG_BINARY, palette, sizeof(palette));
        }
        write_number(kDesktopKey, L"AutoColorization", parts[3]);
        write_number(kAccentKey, L"AccentColorMenu", parts[1]);
        write_number(kAccentKey, L"StartColorMenu", parts[2]);
        if (parts.size() == 6) {
            write_number(kPersonalKey, kPrevalence, parts[4]);
            write_number(kFrameKey, kPrevalence, parts[5]);
        }
        announce_colours();
    });
}

void set_automatic_accent(AccentPlaces places) {
    // At once: the wallpaper that follows is the one it is taken from.
    write_number(kDesktopKey, L"AutoColorization", L"1");
    appearance_worker().post("accent", [places] {
        write_number(kPersonalKey, kPrevalence, places.taskbar ? L"1" : L"0");
        write_number(kFrameKey, kPrevalence, places.titles ? L"1" : L"0");
        announce_colours();
    });
}

void set_accent(unsigned colour, AccentPlaces places) {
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
    restore_accent(with_places(joined({digits, number(3), number(4), automatic.empty() ? L"" : L"0"}), places));
}

unsigned accent_of(const std::wstring& state) {
    const auto parts = parted(state);
    const unsigned long value = parts.size() >= 4 && !parts[1].empty() ? std::wcstoul(parts[1].c_str(), nullptr, 10) : 0xFFD47800;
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
            if (scheme.files[i] == kAbsent) delete_value(kPointerKey, kPointerNames[i]);
            else write_text(kPointerKey, kPointerNames[i], scheme.files[i]);
        }
        SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, SPIF_SENDCHANGE);
    });
}

HICON pointer_picture(const std::wstring& file, int size, unsigned ink) {
    const HCURSOR pointer = file.empty() ? nullptr : static_cast<HCURSOR>(LoadImageW(nullptr, expanded(file).c_str(), IMAGE_CURSOR, 0, 0, LR_LOADFROMFILE));
    ICONINFO parts{};
    if (!pointer || !GetIconInfo(pointer, &parts)) return nullptr;
    BITMAP shape{};
    GetObjectW(parts.hbmMask, sizeof(shape), &shape);
    const int across = std::max<int>(shape.bmWidth, 1), down = std::max<int>(parts.hbmColor ? shape.bmHeight : shape.bmHeight / 2, 1);
    if (parts.hbmColor) DeleteObject(parts.hbmColor);
    DeleteObject(parts.hbmMask);
    const int most = std::max({across, down, size}), width = across * size / most, height = down * size / most;
    // Drawn over black and over white: where the two differ it can be seen through.
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(info.bmiHeader), size, -size, 1, 32, BI_RGB};
    std::uint32_t *dark = nullptr, *bright = nullptr;
    const HBITMAP one = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&dark), nullptr, 0);
    const HBITMAP two = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&bright), nullptr, 0);
    HICON icon = nullptr;
    if (one && two) {
        std::fill(dark, dark + size * size, 0u);
        std::fill(bright, bright + size * size, 0xFFFFFFu);
        const HDC dc = CreateCompatibleDC(nullptr);
        const HGDIOBJ old = SelectObject(dc, one);
        for (const HBITMAP target : {one, two}) {
            SelectObject(dc, target);
            DrawIconEx(dc, (size - width) / 2, (size - height) / 2, pointer, width, height, 0, nullptr, DI_NORMAL);
        }
        GdiFlush();
        SelectObject(dc, old);
        DeleteDC(dc);
        for (int i = 0; i < size * size; ++i) {
            const int low = dark[i] >> 8 & 0xFF, high = bright[i] >> 8 & 0xFF;
            if (low > high) {
                dark[i] = 0xFF000000 | ink;
                continue;
            }
            const unsigned alpha = 255 - (high - low);
            const auto whole = [&](int shift) { return alpha ? std::min(255u, (dark[i] >> shift & 0xFF) * 255 / alpha) << shift : 0; };
            dark[i] = alpha << 24 | whole(16) | whole(8) | whole(0);
        }
        const HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
        ICONINFO made{TRUE, 0, 0, mask, one};
        icon = CreateIconIndirect(&made);
        DeleteObject(mask);
    }
    if (one) DeleteObject(one);
    if (two) DeleteObject(two);
    DestroyCursor(pointer);
    return icon;
}

}  // namespace monilux
