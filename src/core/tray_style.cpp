#include "core/tray_style.h"

#include <algorithm>
#include <cmath>

namespace monilux {

TrayStyle parse_tray_style(std::string_view text) {
    if (text == "rays") return TrayStyle::rays;
    if (text == "sun") return TrayStyle::sun;
    if (text == "monitor") return TrayStyle::monitor;
    return TrayStyle::monilux;
}

std::string_view to_string(TrayStyle style) {
    switch (style) {
    case TrayStyle::rays: return "rays";
    case TrayStyle::sun: return "sun";
    case TrayStyle::monitor: return "monitor";
    default: return "monilux";
    }
}

bool tray_moves(const Settings& settings) {
    return settings.get_int("tray", "moves", settings.get_int("tray", "knob", 1)) != 0;  // knob: its earlier name
}

int approach(int current, int target) {
    return current < target ? current + 1 : current > target ? current - 1 : current;
}

int spin_angle(int frame) {
    if (frame < 0 || frame >= kSpinFrames - 1) return 0;
    return 45 * (frame + 1) / kSpinFrames;
}

float outside_sun(float x, float y, int step) {
    constexpr float kDisc = 0.215f, kFrom = 0.335f, kLongest = 0.11f, kHalfWidth = 0.05f, kEighth = 0.78539816f;
    const float away = std::hypot(x, y);
    // Turned onto the nearest ray, which then lies along the x axis.
    const float turn = std::atan2(y, x), off = turn - std::round(turn / kEighth) * kEighth;
    const float along = away * std::cos(off), beside = away * std::sin(off);
    const float end = kFrom + kLongest * static_cast<float>(std::clamp(step, 0, 10)) / 10.0f;
    const float ray = std::hypot(along - std::clamp(along, kFrom, end), beside) - kHalfWidth;
    return std::min(away - kDisc, ray);
}

int pulse_scale(int frame) {
    constexpr int scales[kPulseFrames] = {70, 82, 94, 112, 106, 100};
    return frame >= 0 && frame < kPulseFrames ? scales[frame] : 100;
}

}  // namespace monilux
