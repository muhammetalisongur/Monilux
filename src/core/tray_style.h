#pragma once

#include <string_view>

#include "core/settings.h"

namespace monilux {

// Where the knob of the tray icon rests when it does not follow the brightness (0 .. 10):
// the same place as in the application icon.
inline constexpr int kRestStep = 8;

// rays: a full sun of our own whose rays grow and shrink with the brightness.
enum class TrayStyle { monilux, rays, sun, monitor };
inline constexpr int kTrayStyles = 4;

TrayStyle parse_tray_style(std::string_view text);  // unknown text: monilux
std::string_view to_string(TrayStyle style);

// Whether the icon answers a change of brightness, by whatever its style can do.
bool tray_moves(const Settings& settings);

// One animation frame of the knob: a step closer to the target.
int approach(int current, int target);

// Size of a Windows glyph icon during the short pulse, in percent; frame 0 .. kPulseFrames-1.
inline constexpr int kPulseFrames = 6;
int pulse_scale(int frame);

// The Windows sun turns by one ray instead (its eight rays look the same every 45 degrees).
inline constexpr int kSpinFrames = 12;
int spin_angle(int frame);  // degrees, 0 again on the last frame

// The sun with the rays, for a square of 1 by 1 around 0,0: how far a point is outside of it (0 or
// less: inside). Its disc stays the same, `step` (0 .. 10) is the length of the rays.
float outside_sun(float x, float y, int step);

// Which of the two Windows suns fits a brightness level.
inline constexpr bool bright_sun(int level) { return level < 0 || level >= 50; }

}  // namespace monilux
