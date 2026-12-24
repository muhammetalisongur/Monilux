#include "core/flyout_layout.h"

#include <algorithm>

namespace monilux {

using namespace flyout;

namespace {
int track_left(bool compact) { return compact ? kPadding + kCompactLabel + kThumbRadius : kPadding + kThumbRadius; }
int track_right(bool compact) { return compact ? kWidth - kPadding - 44 - kThumbRadius : kWidth - kPadding - kThumbRadius; }
int body_height(const RowShapes& rows) {
    int height = kPadding / 2;
    for (const bool compact : rows) height += compact ? kCompactHeight : kRowHeight;
    return height;
}
}

int flyout_height(const RowShapes& rows) { return body_height(rows) + kFooterHeight; }

Rect row_rect(const RowShapes& rows, int row) {
    const int top = body_height(RowShapes(rows.begin(), rows.begin() + row));
    return {0, top, kWidth, top + (rows[row] ? kCompactHeight : kRowHeight)};
}

Rect slider_rect(const RowShapes& rows, int row) {
    const Rect r = row_rect(rows, row);
    if (rows[row]) return {track_left(true) - kThumbRadius, r.top + 4, track_right(true) + kThumbRadius, r.bottom - 4};
    return {kPadding, r.top + 30, kWidth - kPadding, r.top + 58};
}

Rect expander_rect(const RowShapes& rows, int row) {
    const Rect r = row_rect(rows, row);
    return {kWidth - kPadding - 78, r.top + 5, kWidth - kPadding - 54, r.top + 29};
}

Rect footer_button_rect(const RowShapes& rows, int from_right) {
    const int top = body_height(rows) + (kFooterHeight - kButtonSize) / 2;
    const int right = kWidth - kPadding / 2 - from_right * (kButtonSize + 4);
    return {right - kButtonSize, top, right, top + kButtonSize};
}

Rect profile_rect(const RowShapes& rows, int index) {
    const int top = body_height(rows) + (kFooterHeight - kChipSize) / 2;
    const int left = kPadding / 2 + index * (kChipSize + 4);
    return {left, top, left + kChipSize, top + kChipSize};
}

int row_at(const RowShapes& rows, int y) {
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const Rect r = row_rect(rows, i);
        if (y >= r.top && y < r.bottom) return i;
    }
    return -1;
}

int percent_at(int x, bool compact) {
    const int length = track_right(compact) - track_left(compact);
    return std::clamp(((x - track_left(compact)) * 100 + length / 2) / length, 0, 100);
}

int thumb_x(int percent, bool compact) {
    return track_left(compact) + (percent * (track_right(compact) - track_left(compact)) + 50) / 100;
}

int tray_icon_index(bool night, bool light_taskbar, int percent) {
    const int step = (std::clamp(percent, 0, 100) + 5) / 10;
    return (night ? 22 : 0) + (light_taskbar ? 11 : 0) + step;
}

}  // namespace monilux
