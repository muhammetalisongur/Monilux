#include "core/shade.h"

#include <algorithm>

namespace monilux {

Level step_level(Level from, int change, bool below) {
    const int at = from.percent > 0 ? from.percent : -from.shade;
    const int to = std::clamp(at + change, below ? -kDarkestShade : 0, 100);
    return {std::max(to, 0), std::max(-to, 0)};
}

int shade_alpha(int shade) {
    constexpr int kMostOpaque = 204;  // 80 %
    return std::clamp(shade, 0, kDarkestShade) * kMostOpaque / kDarkestShade;
}

}  // namespace monilux
