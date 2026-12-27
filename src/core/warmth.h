#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace monilux {

// How much red, green and blue a monitor shows, and the colour preset it was in: changing a colour
// can move it to a preset of the user's own. 0: it has none.
struct Gains {
    std::uint32_t preset = 0, red = 0, green = 0, blue = 0;
    bool operator==(const Gains&) const = default;
};

std::string gains_text(const Gains& gains);  // as it is kept in the settings
std::optional<Gains> parse_gains(std::string_view text);

// The monitor's own colours made warmer, 0 to 100: from daylight to the light of a bulb.
Gains warm_gains(const Gains& own, int percent);

// Still warm from before, so that its own colours have to be put back. Colours the user chose
// in between are left alone.
bool still_warm(const Gains& now, const Gains& own, int percent);

}  // namespace monilux
