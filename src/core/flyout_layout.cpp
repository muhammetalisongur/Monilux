#include "core/flyout_layout.h"

#include <algorithm>

namespace monilux {

using namespace flyout;

namespace {
constexpr int kTrackLeft = kPadding + kThumbRadius;
constexpr int kTrackRight = kWidth - kPadding - kThumbRadius;
}

int flyout_height(int rows) { return kPadding / 2 + rows * kRowHeight + kFooterHeight; }

Rect row_rect(int row) {
    const int top = kPadding / 2 + row * kRowHeight;
    return {0, top, kWidth, top + kRowHeight};
}

Rect slider_rect(int row) {
    const Rect r = row_rect(row);
    return {kPadding, r.top + 30, kWidth - kPadding, r.top + 58};
}

Rect footer_button_rect(int rows, int from_right) {
    const int top = flyout_height(rows) - kFooterHeight + (kFooterHeight - kButtonSize) / 2;
    const int right = kWidth - kPadding / 2 - from_right * (kButtonSize + 4);
    return {right - kButtonSize, top, right, top + kButtonSize};
}

Rect profile_rect(int rows, int count, int index) {
    constexpr int gap = 4;
    const int space = kWidth - kPadding;  // half a padding at each side
    const int width = (space - gap * (count - 1)) / std::max(count, 1);
    const int left = kPadding / 2 + index * (width + gap);
    const int top = flyout_height(rows);
    return {left, top, left + width, top + kButtonSize};
}

int row_at(int rows, int y) {
    for (int i = 0; i < rows; ++i) {
        const Rect r = row_rect(i);
        if (y >= r.top && y < r.bottom) return i;
    }
    return -1;
}

int percent_at(int x) {
    constexpr int length = kTrackRight - kTrackLeft;
    return std::clamp(((x - kTrackLeft) * 100 + length / 2) / length, 0, 100);
}

int thumb_x(int percent) { return kTrackLeft + (percent * (kTrackRight - kTrackLeft) + 50) / 100; }

int tray_icon_index(bool night, bool light_taskbar, int percent) {
    const int step = (std::clamp(percent, 0, 100) + 5) / 10;
    return (night ? 22 : 0) + (light_taskbar ? 11 : 0) + step;
}

}  // namespace monilux
