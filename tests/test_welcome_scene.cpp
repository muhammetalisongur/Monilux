#include <doctest.h>

#include <cmath>

#include "core/welcome_scene.h"

using namespace monilux;

TEST_CASE("the icon is dragged from the hidden icons onto the taskbar") {
    CHECK(welcome_scene(0).popup == doctest::Approx(0));
    CHECK(welcome_scene(1800).popup == doctest::Approx(1));
    const SceneFrame drag = welcome_scene(2800);
    CHECK(drag.dragging);
    CHECK(drag.icon.x == doctest::Approx(drag.pointer.x));
    CHECK(drag.icon.y == doctest::Approx(drag.pointer.y));
    const SceneFrame after = welcome_scene(3800);
    CHECK(after.moved);
    CHECK(after.room == doctest::Approx(1));
    CHECK(after.icon.x == doctest::Approx(kSceneOnTaskbar.x));
}

TEST_CASE("the wheel changes the level step by step over the icon") {
    CHECK(welcome_scene(4300).level == doctest::Approx(0.8));
    CHECK(welcome_scene(4700).level == doctest::Approx(0.7));
    CHECK(welcome_scene(6000).level == doctest::Approx(0.4));
    CHECK(welcome_scene(5000).wheel == doctest::Approx(1));
    CHECK(welcome_scene(5000).step == 2);
}

TEST_CASE("then it is clicked and the slider is moved") {
    CHECK(welcome_scene(6500).ripple >= 0);
    CHECK(welcome_scene(7000).flyout == doctest::Approx(1));
    const SceneFrame low = welcome_scene(9000);
    CHECK(low.pressed == doctest::Approx(1));
    CHECK(low.level < 0.25f);
    CHECK(low.pointer.y == doctest::Approx(scene_knob(0).y));
    CHECK(welcome_scene(11600).flyout == doctest::Approx(0));
}

TEST_CASE("nothing jumps, also where the loop starts over, and all stays inside") {
    SceneFrame last = welcome_scene(0);
    for (std::uint32_t at = 16; at <= kSceneLoopMs + 16; at += 16) {
        const SceneFrame frame = welcome_scene(at);
        CHECK(std::abs(frame.pointer.x - last.pointer.x) < 14);
        CHECK(std::abs(frame.pointer.y - last.pointer.y) < 14);
        CHECK(std::abs(frame.level - last.level) < 0.05f);
        CHECK(frame.pointer.x >= 0);
        CHECK(frame.pointer.x <= kSceneWidth);
        CHECK(frame.pointer.y >= 0);
        CHECK(frame.pointer.y <= kSceneHeight);
        last = frame;
    }
}

TEST_CASE("the slider that is dragged moves only its own monitor") {
    CHECK(welcome_scene(6000).other == doctest::Approx(welcome_scene(6000).level));
    for (std::uint32_t at = 8000; at <= 11450; at += 50) CHECK(welcome_scene(at).other == doctest::Approx(0.4));
    CHECK(welcome_scene(10200).level == doctest::Approx(0.9));
    CHECK(welcome_scene(11900).other == doctest::Approx(0.8));
}

TEST_CASE("each step can be started on its own, back or forward") {
    for (int step = 0; step < kSceneSteps; ++step) {
        CHECK(welcome_scene(scene_step_start(step)).step == step);
        CHECK(welcome_scene(scene_step_still(step)).step == step);
    }
    CHECK(scene_step_start(-1) == scene_step_start(0));
    CHECK(scene_step_start(9) == scene_step_start(kSceneSteps - 1));
}
