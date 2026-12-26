#pragma once

namespace monilux {

// Below the darkest a monitor can do by itself, Monilux darkens the picture: one scale that
// goes on under 0 %. The shade is only there while the brightness is 0 %.
struct Level {
    int percent = 0;  // brightness, 0 .. 100
    int shade = 0;    // 0 .. 100
};
inline constexpr int kDarkestShade = 100;

// Both as one number, -100 .. 100, and back.
int on_scale(Level level);
Level from_scale(int at);

// `change` from there; without `below` 0 % is the end.
Level step_level(Level from, int change, bool below);

// How opaque the black layer is, 0 .. 255. Never so much that the way back cannot be seen.
int shade_alpha(int shade);

}  // namespace monilux
