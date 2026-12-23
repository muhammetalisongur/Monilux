#include "core/schedule.h"

#include <cstdlib>

namespace monilux {

bool preset_due(std::int64_t since, std::int64_t applied_since, bool locked) {
    // The computed start of one period moves by some seconds with the time of asking.
    return !locked && std::llabs(since - applied_since) > 30;
}

int default_level(Period period) {
    constexpr int levels[kPeriods] = {50, 70, 45, 30, 20};
    return levels[static_cast<int>(period)];
}

const char* period_key(Period period) {
    constexpr const char* keys[kPeriods] = {"sunrise", "solar_noon", "sunset_start", "dusk", "night"};
    return keys[static_cast<int>(period)];
}

}  // namespace monilux
