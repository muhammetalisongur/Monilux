#include "app/key_names.h"

#include <windows.h>

#include <cwchar>

namespace monilux {

std::wstring binding_name(const KeyBinding& binding) {
    std::wstring name;
    if (binding.modifiers & kWin) name += L"Win + ";
    if (binding.modifiers & kControl) name += L"Ctrl + ";
    if (binding.modifiers & kAlt) name += L"Alt + ";
    if (binding.modifiers & kShift) name += L"Shift + ";
    wchar_t other[64]{};
    switch (key_kind(binding.key)) {
    case KeyKind::device:
        swprintf_s(other, L"Device key %04X", binding.key & 0xFFFF);
        return name + other;
    case KeyKind::consumer:
        swprintf_s(other, L"Media key 0x%03X", binding.key & 0xFFFF);
        return name + other;
    case KeyKind::scan: {
        const LONG code = static_cast<LONG>(((binding.key & 0xFF) << 16) | ((binding.key & 0x100) << 16));
        if (GetKeyNameTextW(code, other, ARRAYSIZE(other))) return name + other;
        swprintf_s(other, L"Scan code 0x%03X", binding.key & 0x1FF);
        return name + other;
    }
    case KeyKind::mouse:
        if (binding.key == VK_MBUTTON) return name + L"Middle button";
        if (binding.key == VK_XBUTTON1) return name + L"Back button";
        if (binding.key == VK_XBUTTON2) return name + L"Forward button";
        return name + ((binding.key & 3) == 1 ? L"Wheel left" : L"Wheel right");
    default: break;
    }
    if (binding.key >= VK_F13 && binding.key <= VK_F24) return name + L"F" + std::to_wstring(binding.key - VK_F1 + 1);
    // Keys for which Windows has no useful name.
    const struct { unsigned key; const wchar_t* name; } special[] = {
        {VK_BROWSER_SEARCH, L"Search"}, {VK_BROWSER_HOME, L"Home page"}, {VK_LAUNCH_MAIL, L"Mail"},
        {VK_MEDIA_PLAY_PAUSE, L"Play/Pause"}, {VK_LAUNCH_APP2, L"Calculator"}, {VK_SNAPSHOT, L"Print Screen"}, {VK_PAUSE, L"Pause"},
        {VK_BROWSER_BACK, L"Back"}, {VK_BROWSER_FORWARD, L"Forward"}, {VK_BROWSER_REFRESH, L"Refresh"},
        {VK_BROWSER_STOP, L"Stop"}, {VK_BROWSER_FAVORITES, L"Favorites"}, {VK_VOLUME_MUTE, L"Mute"},
        {VK_VOLUME_DOWN, L"Volume down"}, {VK_VOLUME_UP, L"Volume up"}, {VK_MEDIA_NEXT_TRACK, L"Next track"},
        {VK_MEDIA_PREV_TRACK, L"Previous track"}, {VK_MEDIA_STOP, L"Stop media"}, {VK_LAUNCH_APP1, L"This PC"},
        {VK_LAUNCH_MEDIA_SELECT, L"Media player"}, {VK_SLEEP, L"Sleep"}, {VK_APPS, L"Menu"}, {VK_CLEAR, L"Clear"},
    };
    for (const auto& entry : special) {
        if (entry.key == binding.key) return name + entry.name;
    }
    const UINT scan = MapVirtualKeyW(binding.key, MAPVK_VK_TO_VSC_EX);
    wchar_t text[64]{};
    // Home, the arrows and their like share a place on the keyboard with the digits of the numeric pad,
    // and Windows would give the name of those.
    const bool moves = (binding.key >= VK_PRIOR && binding.key <= VK_DOWN) || binding.key == VK_INSERT || binding.key == VK_DELETE;
    const LONG code = static_cast<LONG>(((scan & 0xFF) << 16) | (moves || (scan & 0xE000) ? (1 << 24) : 0));
    if (scan && GetKeyNameTextW(code, text, ARRAYSIZE(text))) return name + text;
    swprintf_s(text, L"0x%02X", binding.key);
    return name + text;
}

std::vector<std::wstring> binding_parts(const KeyBinding& binding) {
    std::vector<std::wstring> parts;
    if (binding.modifiers & kWin) parts.emplace_back(L"Win");
    if (binding.modifiers & kControl) parts.emplace_back(L"Ctrl");
    if (binding.modifiers & kAlt) parts.emplace_back(L"Alt");
    if (binding.modifiers & kShift) parts.emplace_back(L"Shift");
    if (binding.key) parts.push_back(binding_name({0, binding.key}));
    return parts;
}

}  // namespace monilux
