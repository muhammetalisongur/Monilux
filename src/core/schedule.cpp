#include "core/schedule.h"

#include <algorithm>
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

std::int64_t until_morning(int second_of_day) {
    constexpr int kDay = 24 * 3600, kMorning = 5 * 3600, kShortest = 4 * 3600;
    const int left = (kMorning - second_of_day + kDay) % kDay;
    return left < kShortest ? left + kDay : left;
}

int glide_level(int from, int to, std::int64_t start, std::int64_t end, std::int64_t now) {
    if (now >= end) return to;
    if (now <= start) return from;
    const std::int64_t length = end - start, way = std::abs(to - from);
    const int gone = static_cast<int>((way * (now - start) + length / 2) / length);
    return to > from ? from + gone : from - gone;
}

std::int64_t glide_wait(int from, int to, std::int64_t start, std::int64_t end, std::int64_t now) {
    constexpr std::int64_t kShortest = 5;
    const std::int64_t step = std::max(kShortest, (end - start) / std::max(1, std::abs(to - from)));
    return std::max<std::int64_t>(1, std::min(step, end - now));
}

}  // namespace monilux
