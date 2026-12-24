#include <initializer_list>
#include <doctest.h>

#include "core/flyout_layout.h"

using namespace monilux;

TEST_CASE("height grows by one row per monitor, less for a further slider") {
    CHECK(flyout_height({false, false, false}) - flyout_height({false, false}) == flyout::kRowHeight);
    CHECK(flyout_height({false, true}) - flyout_height({false}) == flyout::kCompactHeight);
}

TEST_CASE("row lookup") {
    const RowShapes rows{false, true, false};
    CHECK(row_at(rows, row_rect(rows, 0).top) == 0);
    CHECK(row_at(rows, row_rect(rows, 1).bottom - 1) == 1);
    CHECK(row_at(rows, row_rect(rows, 2).top) == 2);
    CHECK(row_at(rows, row_rect(rows, 2).bottom) == -1);
    CHECK(row_at(rows, 0) == -1);
}

TEST_CASE("pointer position and thumb are inverse and clamped, in both shapes") {
    for (const bool compact : {false, true}) {
        for (int p = 0; p <= 100; p += 5) CHECK(percent_at(thumb_x(p, compact), compact) == p);
        CHECK(percent_at(-100, compact) == 0);
        CHECK(percent_at(10000, compact) == 100);
    }
}

TEST_CASE("footer buttons sit under the rows and do not overlap") {
    const RowShapes rows{false, false};
    const Rect first = footer_button_rect(rows, 0), second = footer_button_rect(rows, 1);
    CHECK(first.top >= row_rect(rows, 1).bottom);
    CHECK(second.right <= first.left);
    CHECK(first.bottom <= flyout_height(rows));
}

TEST_CASE("profile chips share the footer with the buttons") {
    const RowShapes rows{false, true};
    for (int i = 0; i < flyout::kMostProfiles; ++i) {
        const Rect r = profile_rect(rows, i);
        CHECK(r.top >= row_rect(rows, 1).bottom);
        CHECK(r.bottom <= flyout_height(rows));
        CHECK(r.left >= 0);
        CHECK(r.right < footer_button_rect(rows, 4).left);
        if (i) CHECK(r.left > profile_rect(rows, i - 1).right);
    }
}

TEST_CASE("tray icon index covers theme, day or night and eleven knob positions") {
    CHECK(tray_icon_index(false, false, 0) == 0);
    CHECK(tray_icon_index(false, false, 100) == 10);
    CHECK(tray_icon_index(false, false, 44) == 4);
    CHECK(tray_icon_index(false, false, 45) == 5);
    CHECK(tray_icon_index(false, true, 0) == 11);
    CHECK(tray_icon_index(true, false, 0) == 22);
    CHECK(tray_icon_index(true, true, 250) == 43);
}