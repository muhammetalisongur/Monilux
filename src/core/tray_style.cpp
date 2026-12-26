#include "core/tray_style.h"

namespace monilux {

TrayStyle parse_tray_style(std::string_view text) {
    if (text == "sun") return TrayStyle::sun;
    if (text == "monitor") return TrayStyle::monitor;
    return TrayStyle::monilux;
}

std::string_view to_string(TrayStyle style) {
    switch (style) {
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

int pulse_scale(int frame) {
    constexpr int scales[kPulseFrames] = {70, 82, 94, 112, 106, 100};
    return frame >= 0 && frame < kPulseFrames ? scales[frame] : 100;
}

}  // namespace monilux
