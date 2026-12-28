#include "core/warmth.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>

namespace monilux {
namespace {

constexpr double kDaylight = 65, kPerPercent = 0.53;  // hundreds of kelvins, on the scale of the night light of Windows
constexpr double kLeast = 0.05;  // without any, a monitor could not be told from one that gives no answer

// Green and blue of a black body beside full red, 0 .. 255 (Tanner Helland's approximation,
// good from 1900 K to 6600 K).
double green_of(double kelvins) { return 99.4708025861 * std::log(kelvins) - 161.1195681661; }
double blue_of(double kelvins) { return 138.5177312231 * std::log(std::max(kelvins - 10, 1.0)) - 305.0447927307; }

std::uint32_t part(std::uint32_t own, double share) {
    return static_cast<std::uint32_t>(std::lround(own * std::clamp(share, kLeast, 1.0)));
}

}  // namespace

std::string gains_text(const Gains& gains) {
    return std::to_string(gains.preset) + "," + std::to_string(gains.red) + "," + std::to_string(gains.green) + "," + std::to_string(gains.blue);
}

std::optional<Gains> parse_gains(std::string_view text) {
    std::array<std::uint32_t, 4> values{};
    const char* at = text.data();
    const char* const end = at + text.size();
    for (std::size_t i = 0; i < values.size(); ++i) {
        const auto [next, error] = std::from_chars(at, end, values[i]);
        if (error != std::errc{} || values[i] > 0xFFFF) return std::nullopt;
        const bool last = i + 1 == values.size();
        if (last ? next != end : next == end || *next != ',') return std::nullopt;
        at = last ? next : next + 1;
    }
    return Gains{values[0], values[1], values[2], values[3]};
}

Gains warm_gains(const Gains& own, int percent) {
    const double kelvins = kDaylight - kPerPercent * std::clamp(percent, 0, 100);
    Gains warm = own;
    warm.green = part(own.green, green_of(kelvins) / green_of(kDaylight));
    warm.blue = part(own.blue, blue_of(kelvins) / blue_of(kDaylight));
    return warm;
}

bool still_warm(const Gains& now, const Gains& own, int percent) {
    const Gains warm = warm_gains(own, percent);
    return (now.green == warm.green && warm.green != own.green) || (now.blue == warm.blue && warm.blue != own.blue);
}

}  // namespace monilux
