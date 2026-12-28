#include "app/tray_icons.h"

#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>

#include "core/flyout_layout.h"
#include "../../res/resource.h"

namespace monilux {
namespace {

HFONT icon_font(HDC dc, int height) {
    // Segoe Fluent Icons comes with Windows 11; Windows 10 has Segoe MDL2 Assets.
    for (const wchar_t* family : {L"Segoe Fluent Icons", L"Segoe MDL2 Assets"}) {
        const HFONT font = CreateFontW(-height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                       OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, family);
        const HGDIOBJ previous = SelectObject(dc, font);
        wchar_t used[LF_FACESIZE]{};
        GetTextFaceW(dc, LF_FACESIZE, used);
        SelectObject(dc, previous);
        if (std::wcscmp(used, family) == 0) return font;
        DeleteObject(font);  // Windows substituted another font
    }
    return nullptr;
}

// The glyph is drawn four times larger and averaged down: at tray size, hinting would
// move a turned glyph about from frame to frame.
constexpr int kFine = 4;

struct Bitmap32 {
    HBITMAP handle = nullptr;
    std::uint32_t* pixels = nullptr;
    Bitmap32(HDC dc, int size) {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(info.bmiHeader), size, -size, 1, 32, BI_RGB};
        handle = CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
    }
    Bitmap32(const Bitmap32&) = delete;
    Bitmap32& operator=(const Bitmap32&) = delete;
    ~Bitmap32() {
        if (handle) DeleteObject(handle);
    }
};

HICON sun_icon(COLORREF ink, int size, int step) {
    const HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return nullptr;
    HICON icon = nullptr;
    {
        const Bitmap32 color(dc, size);
        if (color.handle) {
            constexpr int kSamples = 8;
            const std::uint32_t rgb = (GetRValue(ink) << 16) | (GetGValue(ink) << 8) | GetBValue(ink);
            const auto at = [size](int pixel, int sample) { return (pixel + (sample + 0.5f) / kSamples) / size - 0.5f; };
            for (int y = 0; y < size; ++y) {
                for (int x = 0; x < size; ++x) {
                    int covered = 0;
                    for (int j = 0; j < kSamples; ++j) {
                        for (int i = 0; i < kSamples; ++i) covered += outside_sun(at(x, i), at(y, j), step) <= 0;
                    }
                    color.pixels[y * size + x] = static_cast<std::uint32_t>(covered * 255 / (kSamples * kSamples)) << 24 | rgb;
                }
            }
            const HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
            ICONINFO parts{TRUE, 0, 0, mask, color.handle};
            icon = CreateIconIndirect(&parts);
            DeleteObject(mask);
        }
    }
    DeleteDC(dc);
    return icon;
}

HICON glyph_icon(wchar_t glyph, COLORREF ink, int size, int scale, int angle) {
    const HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return nullptr;
    const int big = size * kFine;
    HICON icon = nullptr;
    {
        const Bitmap32 fine(dc, big), color(dc, size);
        const HFONT font = icon_font(dc, big * std::min(scale, 112) / 112);
        if (fine.handle && color.handle && font) {
            const HGDIOBJ old_bitmap = SelectObject(dc, fine.handle);
            const HGDIOBJ old_font = SelectObject(dc, font);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 255, 255));
            if (angle) {
                const float radians = static_cast<float>(angle) * 3.14159265f / 180.0f;
                const float c = std::cos(radians), s = std::sin(radians), mid = big / 2.0f;
                const XFORM turn{c, s, -s, c, mid - c * mid + s * mid, mid - s * mid - c * mid};
                SetGraphicsMode(dc, GM_ADVANCED);
                SetWorldTransform(dc, &turn);
            }
            RECT area{0, 0, big, big};
            DrawTextW(dc, &glyph, 1, &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
            GdiFlush();
            SelectObject(dc, old_font);
            SelectObject(dc, old_bitmap);
            // White on black: the average of each channel is the coverage, the ink's alpha.
            const std::uint32_t rgb = (GetRValue(ink) << 16) | (GetGValue(ink) << 8) | GetBValue(ink);
            for (int y = 0; y < size; ++y) {
                for (int x = 0; x < size; ++x) {
                    unsigned sum = 0;
                    for (int j = 0; j < kFine; ++j) {
                        for (int i = 0; i < kFine; ++i) sum += fine.pixels[(y * kFine + j) * big + x * kFine + i] & 0xFF;
                    }
                    color.pixels[y * size + x] = ((sum / (kFine * kFine)) << 24) | rgb;
                }
            }
            const HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
            ICONINFO parts{TRUE, 0, 0, mask, color.handle};
            icon = CreateIconIndirect(&parts);
            DeleteObject(mask);
        }
        if (font) DeleteObject(font);
    }
    DeleteDC(dc);
    return icon;
}
// The drawings of the build are white; only their shape counts.
HICON tinted(HICON icon, COLORREF ink) {
    ICONINFO parts{};
    if (!icon || !GetIconInfo(icon, &parts)) return icon;
    BITMAP size{};
    HICON result = nullptr;
    const HDC dc = CreateCompatibleDC(nullptr);
    if (dc && parts.hbmColor && GetObjectW(parts.hbmColor, sizeof(size), &size) && size.bmWidth == size.bmHeight) {
        const Bitmap32 color(dc, size.bmWidth);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(info.bmiHeader), size.bmWidth, -size.bmHeight, 1, 32, BI_RGB};
        if (color.handle && GetDIBits(dc, parts.hbmColor, 0, size.bmHeight, color.pixels, &info, DIB_RGB_COLORS)) {
            const std::uint32_t rgb = (GetRValue(ink) << 16) | (GetGValue(ink) << 8) | GetBValue(ink);
            for (int i = 0; i < size.bmWidth * size.bmHeight; ++i) color.pixels[i] = (color.pixels[i] & 0xFF000000) | rgb;
            ICONINFO made{TRUE, 0, 0, parts.hbmMask, color.handle};
            result = CreateIconIndirect(&made);
        }
    }
    if (dc) DeleteDC(dc);
    DeleteObject(parts.hbmColor);
    DeleteObject(parts.hbmMask);
    if (!result) return icon;
    DestroyIcon(icon);
    return result;
}

}  // namespace

HICON make_tray_icon(HINSTANCE instance, const TrayLook& look) {
    // On a light taskbar our orange, dark enough to be read there; black is what everything else has.
    const COLORREF ink = look.on_colour ? RGB(17, 17, 17) : look.light_taskbar ? RGB(194, 65, 12) : RGB(255, 255, 255);
    const int size = GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForSystem());
    if (look.style == TrayStyle::rays) {
        if (const HICON icon = sun_icon(ink, size, look.step)) return icon;
    } else if (look.style != TrayStyle::monilux) {
        // TVMonitor, QuietHours (crescent), Brightness and LowerBrightness in the Windows icon fonts.
        const wchar_t glyph = look.style == TrayStyle::monitor ? L'\uE7F4'
                              : look.night                   ? L'\uE708'
                              : look.bright                  ? L'\uE706'
                                                             : L'\uEC8A';
        if (const HICON icon = glyph_icon(glyph, ink, size, look.bright || look.night || look.style != TrayStyle::sun ? look.scale : look.scale * 82 / 100, look.angle)) {
            return icon;
        }
    }
    const int resource = IDI_TRAY_FIRST + tray_icon_index(look.night, look.step * 10);
    HICON icon = nullptr;
    LoadIconMetric(instance, MAKEINTRESOURCEW(resource), LIM_SMALL, &icon);
    return look.on_colour || look.light_taskbar ? tinted(icon, ink) : icon;
}

}  // namespace monilux
