#include <initializer_list>
#include <doctest.h>

#include "core/flyout_layout.h"

using namespace monilux;

TEST_CASE("height grows by one row per monitor") {
    CHECK(flyout_height(3) - flyout_height(2) == flyout::kRowHeight);
}

TEST_CASE("row lookup") {
    CHECK(row_at(2, row_rect(0).top) == 0);
    CHECK(row_at(2, row_rect(1).bottom - 1) == 1);
    CHECK(row_at(2, row_rect(1).bottom) == -1);
    CHECK(row_at(2, 0) == -1);
}

TEST_CASE("pointer position and thumb are inverse and clamped") {
    for (int p = 0; p <= 100; p += 5) CHECK(percent_at(thumb_x(p)) == p);
    CHECK(percent_at(-100) == 0);
    CHECK(percent_at(10000) == 100);
}

TEST_CASE("footer buttons sit under the rows and do not overlap") {
    const Rect first = footer_button_rect(2, 0), second = footer_button_rect(2, 1);
    CHECK(first.top >= row_rect(1).bottom);
    CHECK(second.right <= first.left);
    CHECK(first.bottom <= flyout_height(2));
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

TEST_CASE("profile buttons share the row under the footer") {
    for (const int count : {1, 2, 4}) {
        for (int i = 0; i < count; ++i) {
            const auto r = monilux::profile_rect(3, count, i);
            CHECK(r.top >= monilux::footer_button_rect(3, 0).bottom);
            CHECK(r.bottom <= monilux::flyout_height(3) + monilux::flyout::kProfilesHeight);
            CHECK(r.left >= 0);
            CHECK(r.right <= monilux::flyout::kWidth);
            if (i) CHECK(r.left > monilux::profile_rect(3, count, i - 1).right);
        }
    }
}
