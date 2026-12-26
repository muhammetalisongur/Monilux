#include "core/ambient.h"

#include <algorithm>
#include <cmath>

namespace monilux {

int light_level(double lux, int dark, int bright) {
    constexpr double kDaylight = 1000;
    const double share = std::isfinite(lux) ? std::log10(std::clamp(lux, 0.0, kDaylight) + 1) / std::log10(kDaylight + 1) : 0;
    return std::clamp(static_cast<int>(std::lround(dark + (bright - dark) * share)), 0, 100);
}

bool light_moved(int last, int target) {
    constexpr int kNoticed = 8;
    return last < 0 || std::abs(target - last) >= kNoticed;
}

}  // namespace monilux
