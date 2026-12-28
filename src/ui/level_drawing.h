#pragma once

#include "ui/canvas.h"

namespace monilux {

// How a level looks in the brightness window; the picture of it in the welcome window is drawn
// with the same strokes. Levels run from 0 to 1.

// A small sun whose rays grow with the brightness.
void draw_level_sun(Canvas& canvas, D2D1_POINT_2F centre, float level, const Palette& colors);

struct LevelSlider {
    float from = 0, to = 0, middle = 0;  // the track
    float level = 0;
    float thickness = 6, radius = 9;
    float hover = 0;      // 0 .. 1
    bool held = false;
};
void draw_level_slider(Canvas& canvas, const LevelSlider& slider, const Palette& colors);

}  // namespace monilux
