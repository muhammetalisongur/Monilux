#pragma once

#include <windows.h>

#include <optional>

namespace monilux {

struct Position {
    double latitude = 0;
    double longitude = 0;
};

// Asks Windows once. Blocks for some seconds: not on the UI thread. nullopt when location
// is turned off or not allowed.
std::optional<Position> read_windows_location();

// Asks Windows for consent (it shows its window the first time) and posts `message` with
// 1 in WPARAM when access is allowed. Call on the UI thread, with a window of ours in front.
void ask_location_access(HWND window, UINT message);

}  // namespace monilux
