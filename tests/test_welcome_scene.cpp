#include <doctest.h>

#include <cmath>

#include "core/welcome_scene.h"

using namespace monilux;

TEST_CASE("the icon is dragged from the hidden icons onto the taskbar") {
    CHECK(welcome_scene(0).popup == doctest::Approx(0));
    CHECK(welcome_scene(1800).popup == doctest::Approx(1));
    CHECK_FALSE(welcome_scene(1800).moved);

    const SceneFrame drag = welcome_scene(2800);
    CHECK(drag.dragging);
    CHECK(drag.step == 1);
    CHECK(drag.icon.x == doctest::Approx(drag.pointer.x));
    CHECK(drag.icon.y == doctest::Approx(drag.pointer.y));

    const SceneFrame after = welcome_scene(3800);
    CHECK(after.moved);
    CHECK(after.icon.y == doctest::Approx(kSceneOnTaskbar.y));
    CHECK(after.landed == doctest::Approx(1));
}

TEST_CASE("then it is clicked and the slider is moved") {
    CHECK(welcome_scene(4600).ripple >= 0);
    CHECK(welcome_scene(5200).flyout == doctest::Approx(1));
    const SceneFrame low = welcome_scene(7200);
    CHECK(low.pressed == doctest::Approx(1));
    CHECK(low.level < 0.3f);
    CHECK(low.pointer.y == doctest::Approx(kSliderY));
    CHECK(welcome_scene(9100).flyout == doctest::Approx(0));
}

TEST_CASE("it starts over without a jump") {
    const SceneFrame end = welcome_scene(kSceneLoopMs - 1), start = welcome_scene(0);
    CHECK(std::abs(end.pointer.x - start.pointer.x) < 1);
    CHECK(end.level == doctest::Approx(start.level));
    CHECK(end.moved == start.moved);
    CHECK(end.flyout == doctest::Approx(start.flyout));
}

TEST_CASE("nothing jumps between two frames and everything stays inside") {
    SceneFrame last = welcome_scene(0);
    for (std::uint32_t at = 16; at <= kSceneLoopMs; at += 16) {
        const SceneFrame frame = welcome_scene(at);
        CHECK(std::abs(frame.pointer.x - last.pointer.x) < 12);
        CHECK(std::abs(frame.pointer.y - last.pointer.y) < 12);
        CHECK(frame.pointer.x >= 0);
        CHECK(frame.pointer.x <= kSceneWidth);
        CHECK(frame.pointer.y >= 0);
        CHECK(frame.pointer.y <= kSceneHeight);
        last = frame;
    }
}
