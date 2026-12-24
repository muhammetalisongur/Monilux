#pragma once

#include <cstdint>
#include <optional>

namespace monilux {

// The five parts of a day, each starting at a position of the sun.
enum class Period { sunrise, solar_noon, sunset_start, dusk, night };
inline constexpr int kPeriods = 5;

// Moments of the sun a change can be tied to, in the order they happen.
enum class SunEvent { dawn, sunrise, solar_noon, golden_hour, sunset_start, sunset, dusk, night };
inline constexpr int kSunEvents = 8;

struct SunState {
    Period period = Period::night;
    std::int64_t since = 0;               // start of the period, Unix seconds (UTC); 0 if unknown
    std::optional<std::int64_t> next;     // start of the next one, none near the poles
    bool dark() const { return period >= Period::sunset_start; }
};

// Minutes to move the morning and the evening by; negative is earlier.
struct SunOffsets {
    int sunrise = 0;
    int sunset = 0;
};

// Latitude north and longitude east, in degrees.
SunState sun_state(std::int64_t now, double latitude, double longitude, SunOffsets offsets = {});

// Unix time of the start of a period on the solar day around `now`; none if the sun
// does not reach that height there.
std::optional<std::int64_t> period_start(Period period, std::int64_t now, double latitude, double longitude);

// Unix time of an event on the solar day around `now`; none if the sun does not get there.
std::optional<std::int64_t> sun_event(SunEvent event, std::int64_t now, double latitude, double longitude);

bool valid_position(double latitude, double longitude);

}  // namespace monilux
