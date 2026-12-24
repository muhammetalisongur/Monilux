#pragma once

#include <vector>

namespace monilux {

// Flyout geometry in device independent pixels.
namespace flyout {
inline constexpr int kWidth = 360;
inline constexpr int kPadding = 16;
inline constexpr int kRowHeight = 64;        // a monitor: its name above its slider
inline constexpr int kCompactHeight = 36;    // contrast or volume: one line
inline constexpr int kCompactLabel = 92;     // room for its name in front of the slider
inline constexpr int kFooterHeight = 48;
inline constexpr int kButtonSize = 36;
inline constexpr int kChipSize = 32;         // saved profiles, at the other end of the footer
inline constexpr int kThumbRadius = 9;
inline constexpr int kMostProfiles = 4;
}

struct Rect {
    int left = 0, top = 0, right = 0, bottom = 0;
    bool contains(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
};

// The rows of the flyout, from the top; true for a one-line row.
using RowShapes = std::vector<bool>;

int flyout_height(const RowShapes& rows);
Rect row_rect(const RowShapes& rows, int row);
Rect slider_rect(const RowShapes& rows, int row);     // the area that reacts to the pointer
Rect expander_rect(const RowShapes& rows, int row);   // opens a monitor's further sliders
Rect footer_button_rect(const RowShapes& rows, int from_right);
Rect profile_rect(const RowShapes& rows, int index);  // in the footer, from the start
int row_at(const RowShapes& rows, int y);             // -1 outside every row
int percent_at(int x, bool compact);                  // slider position of a pointer, 0..100
int thumb_x(int percent, bool compact);

// Offset of the tray icon for a theme, day or night and level, in resource order.
int tray_icon_index(bool night, bool light_taskbar, int percent);

}  // namespace monilux
