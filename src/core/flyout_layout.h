#pragma once

namespace monilux {

// Flyout geometry in device independent pixels.
namespace flyout {
inline constexpr int kWidth = 360;
inline constexpr int kPadding = 16;
inline constexpr int kRowHeight = 64;
inline constexpr int kFooterHeight = 48;
inline constexpr int kButtonSize = 36;
inline constexpr int kThumbRadius = 9;
inline constexpr int kProfilesHeight = 44;  // the row of saved profiles, when there are any
inline constexpr int kMostProfiles = 4;
}

struct Rect {
    int left = 0, top = 0, right = 0, bottom = 0;
    bool contains(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
};

int flyout_height(int rows);
Rect row_rect(int row);
Rect slider_rect(int row);                 // the area that reacts to the pointer
Rect footer_button_rect(int rows, int from_right);
Rect profile_rect(int rows, int count, int index);  // the row below the footer buttons
int row_at(int rows, int y);               // -1 outside every row
int percent_at(int x);                     // slider position of a pointer, 0..100
int thumb_x(int percent);

// Offset of the tray icon for a theme, day or night and level, in resource order.
int tray_icon_index(bool night, bool light_taskbar, int percent);

}  // namespace monilux
