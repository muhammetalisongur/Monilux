#pragma once

#include <windows.h>

#include <optional>
#include <string>
#include <vector>

#include "core/looks.h"

namespace monilux {

// The file of a chosen wallpaper: its own path, or a picture drawn into Monilux's folder the first
// time it is needed. Empty when there is none.
std::wstring picture_file(const std::wstring& choice);
// Windows lays all monitors out the same way. For one that differs the picture is laid out here, on
// a picture as large as that monitor. `place` names whose it is: only the last one of each is kept.
std::wstring laid_picture(const std::wstring& file, int layout, const std::wstring& monitor, const std::wstring& place);
std::wstring screen_sizes();  // of all monitors: such pictures are made for them
bool drawn_picture(const std::wstring& path);  // one of those

// The accent colour of Windows. The state is one line for restore_accent().
std::wstring accent_state();
// Also on Start and the taskbar, and on titles and the edges of windows.
struct AccentPlaces {
    bool taskbar = false, titles = false;
};
AccentPlaces accent_places(const std::wstring& state);
std::wstring with_places(const std::wstring& state, AccentPlaces places);
void set_accent(unsigned colour, AccentPlaces places);
// Windows takes it from the wallpaper from now on, each time one is set.
void set_automatic_accent(AccentPlaces places);
std::optional<unsigned> ask_colour(HWND owner, unsigned colour);  // the dialog of Windows
void restore_accent(const std::wstring& state);
unsigned accent_of(const std::wstring& state);  // 0xRRGGBB

// The pointer schemes of Windows and of the user.
struct PointerScheme {
    std::wstring name;
    std::vector<std::wstring> files;  // as in kPointerNames
};
std::vector<PointerScheme> pointer_schemes();
std::wstring pointer_state();  // one line for parse_pointers()
PointerScheme parse_pointers(const std::wstring& state);
void set_pointers(const PointerScheme& scheme);
// In its own size, made smaller only when it does not fit; `ink`, 0xRRGGBB, stands for what a pointer
// turns into the opposite of the colours under it. The caller destroys it.
HICON pointer_picture(const std::wstring& file, int size, unsigned ink);

}  // namespace monilux
