#include "core/sun.h"

#include <cmath>

namespace monilux {
namespace {

constexpr double kRadians = 3.14159265358979323846 / 180.0;
constexpr double kUnixEpochJulian = 2440587.5;
constexpr double kJ2000 = 2451545.0;
constexpr double kObliquity = 23.4397 * kRadians;

// Height of the sun's centre at which each period starts; solar noon has none.
constexpr double kHeight[kPeriods] = {-0.833, 0.0, -0.3, -6.0, -18.0};

struct SolarDay {
    double transit;      // Julian date of solar noon
    double declination;  // radians
};

// Sunrise equation: https://en.wikipedia.org/wiki/Sunrise_equation
SolarDay solar_day(double day, double longitude) {
    const double mean_noon = day + 0.0009 - longitude / 360.0;
    const double anomaly = (357.5291 + 0.98560028 * mean_noon) * kRadians;
    const double centre = 1.9148 * std::sin(anomaly) + 0.02 * std::sin(2 * anomaly) + 0.0003 * std::sin(3 * anomaly);
    const double ecliptic = anomaly + (centre + 180.0 + 102.9372) * kRadians;
    return {kJ2000 + mean_noon + 0.0053 * std::sin(anomaly) - 0.0069 * std::sin(2 * ecliptic),
            std::asin(std::sin(ecliptic) * std::sin(kObliquity))};
}

double day_number(std::int64_t now, double longitude) {
    const double julian = static_cast<double>(now) / 86400.0 + kUnixEpochJulian;
    return std::round(julian - kJ2000 - 0.0009 + longitude / 360.0);
}

std::int64_t to_unix(double julian) { return std::llround((julian - kUnixEpochJulian) * 86400.0); }

// When the sun's centre passes height degrees, before noon or after it.
std::optional<std::int64_t> at_height(double height, bool morning, double day, double latitude, double longitude) {
    const SolarDay sun = solar_day(day, longitude);
    const double phi = latitude * kRadians;
    const double cosine = (std::sin(height * kRadians) - std::sin(phi) * std::sin(sun.declination)) /
                          (std::cos(phi) * std::cos(sun.declination));
    if (cosine < -1.0 || cosine > 1.0) return std::nullopt;
    const double offset = std::acos(cosine) / (2 * 3.14159265358979323846);
    return to_unix(morning ? sun.transit - offset : sun.transit + offset);
}

std::optional<std::int64_t> start_on(Period period, double day, double latitude, double longitude) {
    if (period == Period::solar_noon) return to_unix(solar_day(day, longitude).transit);
    return at_height(kHeight[static_cast<int>(period)], period == Period::sunrise, day, latitude, longitude);
}

}  // namespace

std::optional<std::int64_t> period_start(Period period, std::int64_t now, double latitude, double longitude) {
    return start_on(period, day_number(now, longitude), latitude, longitude);
}

SunState sun_state(std::int64_t now, double latitude, double longitude, SunOffsets offsets) {
    const double today = day_number(now, longitude);
    SunState state;
    bool found = false;
    for (int offset = -2; offset <= 2; ++offset) {
        for (int i = 0; i < kPeriods; ++i) {
            auto start = start_on(static_cast<Period>(i), today + offset, latitude, longitude);
            if (!start) continue;
            const auto period = static_cast<Period>(i);
            if (period == Period::sunrise) *start += offsets.sunrise * 60;
            else if (period != Period::solar_noon) *start += offsets.sunset * 60;
            if (*start <= now && (!found || *start >= state.since)) {
                state.since = *start;
                state.period = static_cast<Period>(i);
                found = true;
            } else if (*start > now && (!state.next || *start < *state.next)) {
                state.next = *start;
            }
        }
    }
    // Near the poles solar noon is always there but the sun may never rise or set: then
    // the height of the sun decides.
    const SolarDay sun = solar_day(today, longitude);
    const bool never_rises_or_sets = !start_on(Period::sunrise, today, latitude, longitude);
    if (never_rises_or_sets) {
        const double highest = 90.0 - std::abs(latitude - sun.declination / kRadians);
        state.period = highest > -0.833 ? Period::solar_noon : Period::night;
        const auto noon = start_on(Period::solar_noon, today, latitude, longitude);
        state.since = noon && *noon <= now ? *noon : to_unix(solar_day(today - 1, longitude).transit);
    }
    return state;
}

std::optional<std::int64_t> sun_event(SunEvent event, std::int64_t now, double latitude, double longitude) {
    const double day = day_number(now, longitude);
    if (event == SunEvent::solar_noon) return to_unix(solar_day(day, longitude).transit);
    constexpr double heights[kSunEvents] = {-6.0, -0.833, 0.0, 6.0, -0.3, -0.833, -6.0, -18.0};
    return at_height(heights[static_cast<int>(event)], event <= SunEvent::sunrise, day, latitude, longitude);
}

bool valid_position(double latitude, double longitude) {
    return latitude >= -90 && latitude <= 90 && longitude >= -180 && longitude <= 180;
}

}  // namespace monilux
