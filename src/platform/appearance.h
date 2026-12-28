#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/wallpaper_state.h"

namespace monilux {

// Empty when Windows keeps the state in a form Monilux does not know.
std::optional<bool> night_light();
bool set_night_light(bool on);

std::optional<int> night_light_strength();  // 0 to 100; empty like night_light()
bool set_night_light_strength(int percent);

class Worker;
// What tells every window about a change runs here, one after the other.
Worker& appearance_worker();

// Writes the system colours first and the app colours second, telling every window in
// between: writing both at once can leave other taskbars in the old colour. `taskbar`: of the
// taskbar and Start, which may keep a colour of their own.
void set_light_theme(bool light, bool taskbar);
// The theme asked for, also while Windows is still being told.
bool light_theme();
bool light_taskbar();

// Each picture with its monitor, or one without for all of them; `layout` as Windows counts them, -1 to leave it.
void set_wallpapers(const std::vector<std::pair<std::wstring, std::wstring>>& pictures, int layout);
// Windows shows the pictures of the folder in turn, by itself.
void set_wallpaper_slides(const std::wstring& folder, int minutes, bool shuffle, int layout);
std::optional<Wallpaper> current_wallpaper();  // empty when Windows does not tell
void restore_wallpaper(const Wallpaper& wallpaper);
// A small view of a picture, or of the first one in a folder, with round corners; the caller destroys it.
HICON picture_preview(const std::wstring& path);
// A plain desktop; 0xRRGGBB.
void set_wallpaper_colour(unsigned colour);
HICON drawn_preview(const std::function<unsigned(float across, float down)>& pixel, int width = 160, int height = 90, float round = 24);
std::vector<std::wstring> windows_pictures();  // all that come with Windows, its own two first
std::wstring windows_wallpaper(bool light);  // the picture that comes with Windows
std::wstring choose_picture(HWND owner);     // empty when cancelled
std::wstring choose_folder(HWND owner);

}  // namespace monilux
