#include "core/shade.h"

#include <algorithm>

namespace monilux {

int on_scale(Level level) { return level.percent > 0 ? level.percent : -level.shade; }

Level from_scale(int at) {
    at = std::clamp(at, -kDarkestShade, 100);
    return {std::max(at, 0), std::max(-at, 0)};
}

Level step_level(Level from, int change, bool below) {
    const int to = on_scale(from) + change;
    return from_scale(below ? to : std::max(to, 0));
}

int shade_alpha(int shade) {
    constexpr int kMostOpaque = 204;  // 80 %
    return std::clamp(shade, 0, kDarkestShade) * kMostOpaque / kDarkestShade;
}

}  // namespace monilux
