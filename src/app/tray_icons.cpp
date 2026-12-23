#include "app/tray_icons.h"

#include <commctrl.h>

#include <algorithm>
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

HICON glyph_icon(wchar_t glyph, COLORREF ink, int size, int scale) {
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(info.bmiHeader), size, -size, 1, 32, BI_RGB};
    std::uint32_t* pixels = nullptr;
    const HDC dc = CreateCompatibleDC(nullptr);
    const HBITMAP color = CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
    const HFONT font = dc ? icon_font(dc, size * std::min(scale, 112) / 112) : nullptr;
    HICON icon = nullptr;
    if (color && font) {
        const HGDIOBJ old_bitmap = SelectObject(dc, color);
        const HGDIOBJ old_font = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        RECT area{0, 0, size, size};
        DrawTextW(dc, &glyph, 1, &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
        GdiFlush();
        // White on black: each channel is the coverage, which becomes the alpha of the ink.
        const std::uint32_t rgb = (GetRValue(ink) << 16) | (GetGValue(ink) << 8) | GetBValue(ink);
        for (int i = 0; i < size * size; ++i) pixels[i] = ((pixels[i] & 0xFF) << 24) | rgb;
        SelectObject(dc, old_font);
        SelectObject(dc, old_bitmap);

        const HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
        ICONINFO parts{TRUE, 0, 0, mask, color};
        icon = CreateIconIndirect(&parts);
        DeleteObject(mask);
    }
    if (font) DeleteObject(font);
    if (color) DeleteObject(color);
    if (dc) DeleteDC(dc);
    return icon;
}

}  // namespace

HICON make_tray_icon(HINSTANCE instance, const TrayLook& look) {
    if (look.style != TrayStyle::monilux) {
        // Brightness (sun), QuietHours (crescent) and TVMonitor in the Windows icon fonts.
        const wchar_t glyph = look.style == TrayStyle::monitor ? L'\uE7F4' : look.night ? L'\uE708' : L'\uE706';
        const int size = GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForSystem());
        if (const HICON icon = glyph_icon(glyph, look.light_taskbar ? RGB(17, 17, 17) : RGB(255, 255, 255), size, look.scale)) {
            return icon;
        }
    }
    const int resource = IDI_TRAY_FIRST + tray_icon_index(look.night, look.light_taskbar, look.step * 10);
    HICON icon = nullptr;
    LoadIconMetric(instance, MAKEINTRESOURCEW(resource), LIM_SMALL, &icon);
    return icon;
}

}  // namespace monilux
