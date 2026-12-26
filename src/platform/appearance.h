#pragma once

#include <windows.h>

#include <optional>
#include <string>

namespace monilux {

// Empty when Windows keeps the state in a form Monilux does not know.
std::optional<bool> night_light();
bool set_night_light(bool on);

std::optional<int> night_light_strength();  // 0 to 100; empty like night_light()
bool set_night_light_strength(int percent);

// Writes the system colours first and the app colours second, telling every window in
// between: writing both at once can leave other taskbars in the old colour.
void set_light_theme(bool light);
// The theme asked for, also while Windows is still being told.
bool light_theme();

void set_wallpaper(const std::wstring& path);
// Windows shows the pictures of the folder in turn, by itself.
void set_wallpaper_slides(const std::wstring& folder, int minutes, bool shuffle);
std::wstring windows_wallpaper(bool light);  // the picture that comes with Windows
std::wstring choose_picture(HWND owner);     // empty when cancelled
std::wstring choose_folder(HWND owner);

}  // namespace monilux
