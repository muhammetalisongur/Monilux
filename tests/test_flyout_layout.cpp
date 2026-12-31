#include <initializer_list>
#include <doctest.h>

#include "core/flyout_layout.h"

using namespace monilux;

namespace {
constexpr auto monitor = RowShape::Kind::monitor;
constexpr auto slider = RowShape::Kind::slider;
constexpr auto choices = RowShape::Kind::choices;
}

TEST_CASE("height grows by one card per monitor, less for a further slider") {
    CHECK(flyout_height({{monitor}, {monitor}, {monitor}}, 0) - flyout_height({{monitor}, {monitor}}, 0) ==
          flyout::kRowHeight + flyout::kCardGap);
    CHECK(flyout_height({{monitor}, {slider}}, 0) - flyout_height({{monitor}}, 0) == flyout::kCompactHeight);
    CHECK(flyout_height({{monitor}}, 2) - flyout_height({{monitor}}, 0) == flyout::kProfilesHeight);
}

TEST_CASE("without a monitor there is room for the line that says so") {
    CHECK(flyout_height({}, 0) == flyout::kMargin + flyout::kEmptyHeight + flyout::kMargin + flyout::kFooterHeight);
    CHECK(flyout_height({}, 0) < flyout_height({{monitor}}, 0));
}

TEST_CASE("row lookup") {
    const RowShapes rows{{monitor}, {slider}, {monitor}};
    CHECK(row_at(rows, row_rect(rows, 0).top) == 0);
    CHECK(row_at(rows, row_rect(rows, 1).bottom - 1) == 1);
    CHECK(row_at(rows, row_rect(rows, 1).bottom + 1) == -1);  // between two cards
    CHECK(row_at(rows, row_rect(rows, 2).top) == 2);
    CHECK(row_at(rows, row_rect(rows, 2).bottom) == -1);
    CHECK(row_at(rows, 0) == -1);
}

TEST_CASE("an open card holds everything of its monitor, and nothing overlaps") {
    const RowShapes rows{{monitor}, {slider}, {choices, 5, true}, {monitor}};
    const Rect card = card_rect(rows, 0);
    CHECK(card.bottom == row_rect(rows, 2).bottom);
    CHECK(card_rect(rows, 3).top == card.bottom + flyout::kCardGap);
    CHECK(header_rect(rows, 0).bottom <= slider_rect(rows, 0).top);
    CHECK(slider_rect(rows, 2).right == 0);
    CHECK(pair_rect(rows, 0).top >= header_rect(rows, 0).top);
    CHECK(pair_rect(rows, 0).bottom <= header_rect(rows, 0).bottom);
    CHECK(pair_rect(rows, 0).right < header_rect(rows, 0).right);
    for (int i = 0; i < 5; ++i) {
        const Rect r = choice_rect(rows, 2, i);
        CHECK(r.left >= card.left);
        CHECK(r.right <= card.right);
        CHECK(r.top >= row_rect(rows, 1).bottom);
        CHECK(r.bottom <= card.bottom);
        if (i % flyout::kChoicesPerLine) CHECK(r.left > choice_rect(rows, 2, i - 1).right);
    }
}

TEST_CASE("pointer position and thumb are inverse and clamped, in both shapes") {
    for (const bool compact : {false, true}) {
        for (int p = 0; p <= 100; p += 5) CHECK(percent_at(thumb_x(p, compact), compact) == p);
        CHECK(percent_at(-100, compact) == 0);
        CHECK(percent_at(10000, compact) == 100);
    }
}

TEST_CASE("footer buttons and profiles sit under the cards and do not overlap") {
    const RowShapes rows{{monitor}, {monitor}};
    for (int count = 1; count <= flyout::kMostProfiles; ++count) {
        const Rect first = footer_button_rect(rows, count, 0, false), second = footer_button_rect(rows, count, 1, false);
        CHECK(first.right <= second.left);
        CHECK(footer_button_rect(rows, count, 3, false).right <= footer_button_rect(rows, count, 0, true).left);
        for (const int buttons : {7, 8, 9}) {  // as many as there are, undo included
            CHECK(footer_button_rect(rows, count, buttons - 1, false, buttons).right <= footer_button_rect(rows, count, 0, true).left);
        }
        CHECK(first.bottom <= flyout_height(rows, count));
        for (int i = 0; i < count; ++i) {
            const Rect r = profile_rect(rows, count, i);
            CHECK(r.top >= row_rect(rows, 1).bottom);
            CHECK(r.bottom <= first.top);
            CHECK(r.right <= flyout::kWidth);
            if (i) CHECK(r.left > profile_rect(rows, count, i - 1).right);
        }
    }
}

TEST_CASE("without footer buttons there is no footer") {
    CHECK(flyout_height({{monitor}}, 0) - flyout_height({{monitor}}, 0, false) == flyout::kFooterHeight);
}

TEST_CASE("the panel comes out from behind the taskbar and never lies over it") {
    // Rests at 500 .. 900, the taskbar starts at 912.
    for (float hidden = 1; hidden >= 0; hidden -= 0.05f) {
        const Emerging at = emerge(500, 400, 912, true, hidden);
        CHECK(at.top + at.height <= 913);
        CHECK(at.height >= 1);
        CHECK(at.shift == 0);
    }
    CHECK(emerge(500, 400, 912, true, 1).top == 912);
    CHECK(emerge(500, 400, 912, true, 0).top == 500);
    CHECK(emerge(500, 400, 912, true, 0).height == 400);
    // A taskbar at the top, down to 48: the contents move, the edge stays.
    const Emerging half = emerge(60, 400, 48, false, 0.5f);
    CHECK(half.top == 48);
    CHECK(half.height == 206);
    CHECK(half.shift == -194);
    CHECK(emerge(60, 400, 48, false, 0).top == 60);
    CHECK(emerge(60, 400, 48, false, 0).shift == 0);
}

TEST_CASE("tray icon index covers day or night and eleven knob positions") {
    CHECK(tray_icon_index(false, 0) == 0);
    CHECK(tray_icon_index(false, 100) == 10);
    CHECK(tray_icon_index(false, 44) == 4);
    CHECK(tray_icon_index(false, 45) == 5);
    CHECK(tray_icon_index(true, 0) == 11);
    CHECK(tray_icon_index(true, 250) == 21);
}
TEST_CASE("a carried card takes the place it was brought to") {
    const std::vector<int> heights{72, 72, 200};
    const auto still = carry_card(heights, 1, 10);
    CHECK(still.place == 1);
    CHECK(still.tops == std::vector<int>{10, 88, 166});
    const auto up = carry_card(heights, 1, -50);
    CHECK(up.place == 0);
    CHECK(up.tops == std::vector<int>{88, 10, 166});
    const auto down = carry_card(heights, 0, 220);  // past both, one of them open
    CHECK(down.place == 2);
    CHECK(down.tops == std::vector<int>{294, 10, 88});
    CHECK(carry_card(heights, 2, -9999).place == 0);
    CHECK(carry_card(heights, 0, 9999).place == 2);
    CHECK(carry_card({72}, 0, 500).place == 0);
}

TEST_CASE("the buttons of a card's last line share its width") {
    const auto width = [](int count, int choice) {
        const RowShapes rows{{RowShape::Kind::choices, count, true}};
        const Rect r = choice_rect(rows, 0, choice);
        const Rect card = row_rect(rows, 0);
        CHECK(r.left > card.left);
        CHECK(r.right < card.right);
        return r.right - r.left;
    };
    CHECK(width(1, 0) > 2 * width(2, 0));
    CHECK(width(2, 0) == width(2, 1));
    CHECK(width(2, 0) > width(3, 0));
    CHECK(width(4, 0) == width(3, 0));  // a full line keeps its three equal buttons
    CHECK(width(4, 3) == width(1, 0));
}
