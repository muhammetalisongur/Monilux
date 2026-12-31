#include "core/flyout_layout.h"

#include <algorithm>
#include <cmath>

namespace monilux {

using namespace flyout;

namespace {
int track_left(bool compact) { return compact ? kPadding + kCompactLabel + kThumbRadius : kPadding + kThumbRadius; }
int track_right(bool compact) { return compact ? kWidth - kPadding - 44 - kThumbRadius : kWidth - kPadding - kThumbRadius; }
int height_of(const RowShape& shape) {
    int height = kRowHeight;
    if (shape.kind == RowShape::Kind::slider) height = kCompactHeight;
    if (shape.kind == RowShape::Kind::choices) {
        const int lines = (shape.count + kChoicesPerLine - 1) / kChoicesPerLine;
        height = lines * (kChoiceHeight + kChoiceGap) + 4;
    }
    return height + (shape.last ? 8 : 0);
}

// Where a row starts; past the end, where the cards stop.
int top_of(const RowShapes& rows, int row) {
    int top = kMargin;
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        if (i > 0 && rows[i].kind == RowShape::Kind::monitor) top += kCardGap;
        if (i == row) return top;
        top += height_of(rows[i]);
    }
    return top;
}

// Without cards the panel keeps room for the line that says why it is empty.
int body_height(const RowShapes& rows) {
    if (rows.empty()) return kMargin + kEmptyHeight + kMargin;
    return top_of(rows, static_cast<int>(rows.size())) + kMargin;
}
int footer_top(const RowShapes& rows, int profiles) { return body_height(rows) + (profiles > 0 ? kProfilesHeight : 0); }
}

int flyout_height(const RowShapes& rows, int profiles, bool footer) {
    return footer_top(rows, profiles) + (footer ? kFooterHeight : 0);
}

Rect row_rect(const RowShapes& rows, int row) {
    const int top = top_of(rows, row);
    return {kMargin, top, kWidth - kMargin, top + height_of(rows[row])};
}

Rect card_rect(const RowShapes& rows, int row) {
    Rect card = row_rect(rows, row);
    for (int i = row + 1; i < static_cast<int>(rows.size()) && rows[i].kind != RowShape::Kind::monitor; ++i) {
        card.bottom = row_rect(rows, i).bottom;
    }
    return card;
}

Rect slider_rect(const RowShapes& rows, int row) {
    const Rect r = row_rect(rows, row);
    if (rows[row].kind == RowShape::Kind::choices) return {};
    if (rows[row].kind == RowShape::Kind::slider) {
        return {track_left(true) - kThumbRadius, r.top + 4, track_right(true) + kThumbRadius, r.top + kCompactHeight - 4};
    }
    return {kPadding, r.top + kHeaderHeight, kWidth - kPadding, r.top + kRowHeight - 6};
}

Rect header_rect(const RowShapes& rows, int row) {
    const Rect r = row_rect(rows, row);
    return {r.left, r.top, r.right, r.top + kHeaderHeight};
}

Rect pair_rect(const RowShapes& rows, int row) {
    const Rect r = row_rect(rows, row);
    constexpr int kRight = kWidth - kPadding - 72;  // the value and the arrow stand there
    return {kRight - kPairSize, r.top + 9, kRight, r.top + 9 + kPairSize};
}

// The buttons of a line share its width, so that a line that is not full leaves room for longer words.
Rect choice_rect(const RowShapes& rows, int row, int choice) {
    const Rect r = row_rect(rows, row);
    const int before = choice / kChoicesPerLine * kChoicesPerLine;
    const int in_line = std::clamp(rows[row].count - before, 1, kChoicesPerLine);
    const int width = (kWidth - 2 * kPadding - (in_line - 1) * kChoiceGap) / in_line;
    const int left = kPadding + choice % kChoicesPerLine * (width + kChoiceGap);
    const int top = r.top + 4 + choice / kChoicesPerLine * (kChoiceHeight + kChoiceGap);
    return {left, top, left + width, top + kChoiceHeight};
}

Rect footer_button_rect(const RowShapes& rows, int profiles, int slot, bool at_end, int count) {
    // Those at the end keep their size; when all the others are there, they are a little narrower.
    const int width = !at_end && count > 8 ? kButtonSize - 4 : kButtonSize, step = width + (count > 8 ? 2 : count > 7 ? 3 : 4);
    const int top = footer_top(rows, profiles) + (kFooterHeight - kButtonSize) / 2;
    const int left = at_end ? kWidth - kMargin - kButtonSize - slot * step : kMargin + slot * step;
    return {left, top, left + width, top + kButtonSize};
}

// The profiles share the width.
Rect profile_rect(const RowShapes& rows, int profiles, int index) {
    const int width = (kWidth - 2 * kMargin - (profiles - 1) * kChoiceGap) / profiles;
    const int left = kMargin + index * (width + kChoiceGap), top = body_height(rows);
    return {left, top, left + width, top + kProfileSize};
}

Carried carry_card(const std::vector<int>& heights, int from, int moved) {
    const int count = static_cast<int>(heights.size());
    std::vector<int> tops(heights.size());
    for (int i = 0, top = kMargin; i < count; top += heights[i++] + kCardGap) tops[i] = top;
    const int top = tops[from] + moved, bottom = top + heights[from];
    Carried result{from, tops};
    std::vector<int> order;
    for (int i = 0; i < count; ++i) {
        if (i != from) order.push_back(i);
        const int middle = tops[i] + heights[i] / 2;
        if (i < from && top < middle) --result.place;
        if (i > from && bottom > middle) ++result.place;
    }
    order.insert(order.begin() + result.place, from);
    int next = kMargin;
    for (const int i : order) {
        result.tops[i] = next;
        next += heights[i] + kCardGap;
    }
    return result;
}

int row_at(const RowShapes& rows, int y) {
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const Rect r = row_rect(rows, i);
        if (y >= r.top && y < r.bottom) return i;
    }
    return -1;
}

Emerging emerge(int top, int height, int edge, bool below, float hidden) {
    const int gap = below ? edge - top - height : top - edge;
    const int moved = static_cast<int>(std::lround(std::clamp(hidden, 0.0f, 1.0f) * static_cast<float>(height + gap)));
    if (below) return {top + moved, std::max(1, std::min(height, edge - top - moved)), 0};
    const int from = top - moved;
    return {std::max(from, edge), std::max(1, std::min(height, from + height - edge)), std::min(0, from - edge)};
}

int percent_at(int x, bool compact) {
    const int length = track_right(compact) - track_left(compact);
    return std::clamp(((x - track_left(compact)) * 100 + length / 2) / length, 0, 100);
}

int thumb_x(int percent, bool compact) {
    return track_left(compact) + (percent * (track_right(compact) - track_left(compact)) + 50) / 100;
}

int tray_icon_index(bool night, int percent) {
    const int step = (std::clamp(percent, 0, 100) + 5) / 10;
    return (night ? 11 : 0) + step;
}

}  // namespace monilux
