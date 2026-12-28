#include "ui/level_drawing.h"

#include <cmath>

namespace monilux {

void draw_level_sun(Canvas& canvas, D2D1_POINT_2F centre, float level, const Palette& colors) {
    const auto color = mix(colors.secondary, colors.sun, level);
    canvas.circle(centre, 2.5f + 1.5f * level, color);
    for (int ray = 0; ray < 8; ++ray) {
        const float angle = ray * 0.7853982f;
        const float from = 5.5f + level, to = from + 0.5f + 2.5f * level;
        canvas.line({centre.x + from * std::cos(angle), centre.y + from * std::sin(angle)},
                    {centre.x + to * std::cos(angle), centre.y + to * std::sin(angle)}, color, 1.5f);
    }
}

void draw_level_slider(Canvas& canvas, const LevelSlider& s, const Palette& colors) {
    const float at = s.from + (s.to - s.from) * s.level, thickness = s.thickness + s.hover;
    canvas.line({s.from, s.middle}, {s.to, s.middle}, colors.track, thickness);
    // The filled part runs from violet to orange and warms up as the level rises.
    const auto end = mix(colors.low, colors.high, s.level);
    canvas.gradient({s.from, s.middle}, {at, s.middle}, colors.low, end, thickness);
    auto glow = end;
    glow.a = 0.14f + 0.18f * s.hover;
    canvas.circle({at, s.middle}, s.radius + 2.0f + 3.0f * s.level + 3.0f * s.hover, glow);
    canvas.circle({at, s.middle}, s.radius + s.hover, colors.thumb);
    canvas.circle({at, s.middle}, s.radius * 0.45f + (s.held ? 1.5f : 0.0f), end);
}

}  // namespace monilux
