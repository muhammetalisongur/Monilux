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
    // Keys for which Windows has no useful name.
    const struct { unsigned key; const wchar_t* name; } special[] = {
        {VK_BROWSER_SEARCH, L"Search"}, {VK_BROWSER_HOME, L"Home page"}, {VK_LAUNCH_MAIL, L"Mail"},
        {VK_MEDIA_PLAY_PAUSE, L"Play/Pause"}, {VK_LAUNCH_APP2, L"Calculator"}, {VK_SNAPSHOT, L"Print Screen"}, {VK_PAUSE, L"Pause"},
    };
    for (const auto& entry : special) {
        if (entry.key == binding.key) return name + entry.name;
    }
    const UINT scan = MapVirtualKeyW(binding.key, MAPVK_VK_TO_VSC_EX);
    wchar_t text[64]{};
    const LONG code = static_cast<LONG>(((scan & 0xFF) << 16) | ((scan & 0xE000) ? (1 << 24) : 0));
    if (scan && GetKeyNameTextW(code, text, ARRAYSIZE(text))) return name + text;
    swprintf_s(text, L"0x%02X", binding.key);
    return name + text;
}

}  // namespace monilux
