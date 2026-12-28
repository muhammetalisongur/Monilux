#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace monilux {

struct Display {
    std::wstring id;          // monitor device path, stable across restarts
    std::wstring name;        // friendly name, may be empty
    std::wstring gdi_device;  // \\.\DISPLAYn
    bool internal = false;    // built-in panel
    int left = 0;             // desktop position
};

// Active display paths only.
std::vector<Display> active_displays();
// Ids of the monitors that show the screen a window is mostly on: several when they are clones.
std::vector<std::wstring> monitors_of(HWND window);
// The same for the screen under the pointer while it is over the bare desktop, else none: the desktop
// is one window across all screens and does not tell where it was clicked.
std::vector<std::wstring> monitors_of_pointed_desktop();
// Whether a window is the desktop itself.
bool is_desktop(HWND window);

}  // namespace monilux
