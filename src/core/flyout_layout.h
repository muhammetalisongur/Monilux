#pragma once

#include <vector>

namespace monilux {

// Flyout geometry in device independent pixels. Every monitor is a card: its name above its
// slider, and when it is open further sliders and buttons under them.
namespace flyout {
inline constexpr int kWidth = 368;
inline constexpr int kMargin = 10;           // around the cards
inline constexpr int kCardGap = 6;           // between them
inline constexpr int kPadding = kMargin + 14;  // where the contents of a card start
inline constexpr int kRowHeight = 72;        // a monitor: its name above its slider
inline constexpr int kEmptyHeight = 54;      // instead of the cards: the line that says there is none
inline constexpr int kHeaderHeight = 36;     // of that, the part a click opens
inline constexpr int kPairSize = 26;         // the button in the header, before the value
inline constexpr int kCompactHeight = 38;    // contrast or volume: one line
inline constexpr int kCompactLabel = 110;    // room for its name in front of the slider
inline constexpr int kChoiceHeight = 32, kChoiceGap = 6, kChoicesPerLine = 3;
inline constexpr int kProfilesHeight = 44;   // the saved profiles, above the footer
inline constexpr int kProfileSize = 34;
inline constexpr int kFooterHeight = 52;
inline constexpr int kButtonSize = 36;
inline constexpr int kThumbRadius = 9;
inline constexpr int kMostProfiles = 4;
}

struct Rect {
    int left = 0, top = 0, right = 0, bottom = 0;
    bool contains(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
};

struct RowShape {
    enum class Kind { monitor, slider, choices };
    Kind kind = Kind::monitor;
    int count = 0;      // choices: how many buttons
    bool last = false;  // the last one of an open card: a little room under it
};
using RowShapes = std::vector<RowShape>;

int flyout_height(const RowShapes& rows, int profiles, bool footer = true);
Rect row_rect(const RowShapes& rows, int row);
Rect card_rect(const RowShapes& rows, int row);       // of the monitor in `row`, with what is open under it
Rect slider_rect(const RowShapes& rows, int row);     // the area that reacts to the pointer; empty for choices
Rect header_rect(const RowShapes& rows, int row);     // opens a monitor's card
Rect pair_rect(const RowShapes& rows, int row);       // in it: joins the monitor with others
Rect choice_rect(const RowShapes& rows, int row, int choice);
// The settings stand at the end of the footer, the other buttons side by side at its start:
// `count` of them, which move a little closer when there are many.
Rect footer_button_rect(const RowShapes& rows, int profiles, int slot, bool at_end, int count = 1);
Rect profile_rect(const RowShapes& rows, int profiles, int index);
// A card that is carried up or down by `moved`: the place it would take and where every card is then,
// by its old place. It passes another one when its edge reaches the middle of that one.
struct Carried {
    int place = 0;
    std::vector<int> tops;
};
Carried carry_card(const std::vector<int>& heights, int from, int moved);
int row_at(const RowShapes& rows, int y);             // -1 outside every row
// Where the window is while it comes out from behind the edge of the taskbar, or goes back:
// `hidden` runs from 1 to 0. Only what is past the edge is there, so nothing ever lies over the
// taskbar or on a monitor below. `shift` is what the contents are moved by inside it.
struct Emerging {
    int top = 0, height = 0, shift = 0;
};
Emerging emerge(int top, int height, int edge, bool below, float hidden);
int percent_at(int x, bool compact);                  // slider position of a pointer, 0..100
int thumb_x(int percent, bool compact);

// Offset of the tray icon for a theme, day or night and level, in resource order.
int tray_icon_index(bool night, int percent);

}  // namespace monilux
