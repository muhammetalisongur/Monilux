#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "core/looks.h"

namespace monilux {

// The file of a chosen wallpaper: its own path, or a picture drawn into Monilux's folder the first
// time it is needed. Empty when there is none.
std::wstring picture_file(const std::wstring& choice);
bool drawn_picture(const std::wstring& path);  // one of those

// The accent colour of Windows. The state is one line for restore_accent().
std::wstring accent_state();
void set_accent(unsigned colour);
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
HICON pointer_picture(const std::wstring& file);  // the caller destroys it

}  // namespace monilux
