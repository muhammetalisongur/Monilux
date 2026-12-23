#pragma once

#include <algorithm>
#include <cstdint>

namespace monilux {

// Progress 0..1 of the `index`-th of a series that starts one after another: each waits
// `delay` ms longer than the one before and takes `duration` ms, slowing towards the end.
inline float stagger(std::uint64_t elapsed, int index, std::uint32_t delay, std::uint32_t duration) {
    const std::uint64_t start = static_cast<std::uint64_t>(std::max(index, 0)) * delay;
    if (elapsed <= start) return 0;
    if (duration == 0 || elapsed >= start + duration) return 1;
    const float left = 1.0f - static_cast<float>(elapsed - start) / static_cast<float>(duration);
    return 1.0f - left * left * left;
}

}  // namespace monilux
