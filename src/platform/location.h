#pragma once

#include <optional>

namespace monilux {

struct Position {
    double latitude = 0;
    double longitude = 0;
};

// Asks Windows once. Blocks for some seconds: not on the UI thread. nullopt when location
// is turned off or not allowed.
std::optional<Position> read_windows_location();

}  // namespace monilux
