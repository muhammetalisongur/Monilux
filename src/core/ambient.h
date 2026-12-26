#pragma once

namespace monilux {

// Brightness for the light in the room. The eye judges light by ratios, so the way from
// `dark` (no light) to `bright` (daylight at a window, 1000 lux) follows its logarithm.
int light_level(double lux, int dark, int bright);

// Small changes, a cloud or a hand, are not followed. `last` < 0: nothing was set yet.
bool light_moved(int last, int target);

}  // namespace monilux
