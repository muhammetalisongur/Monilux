#pragma once

#include <windows.h>

#include <optional>
#include <string>

namespace monilux {

// Empty when Windows keeps the state in a form Monilux does not know.
std::optional<bool> night_light();
bool set_night_light(bool on);

// Writes the system colours first and the app colours second, telling every window in
// between: writing both at once can leave other taskbars in the old colour.
void set_light_theme(bool light);
// The theme asked for, also while Windows is still being told.
bool light_theme();

void set_wallpaper(const std::wstring& path);
std::wstring windows_wallpaper(bool light);  // the picture that comes with Windows
std::wstring choose_picture(HWND owner);     // empty when cancelled

}  // namespace monilux
