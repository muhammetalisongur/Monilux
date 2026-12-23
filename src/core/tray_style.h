#pragma once

#include <string_view>

namespace monilux {

enum class TrayStyle { monilux, sun, monitor };

TrayStyle parse_tray_style(std::string_view text);  // unknown text: monilux
std::string_view to_string(TrayStyle style);

// One animation frame of the knob: a step closer to the target.
int approach(int current, int target);

// Size of a Windows glyph icon during the short pulse, in percent; frame 0 .. kPulseFrames-1.
inline constexpr int kPulseFrames = 6;
int pulse_scale(int frame);

}  // namespace monilux
