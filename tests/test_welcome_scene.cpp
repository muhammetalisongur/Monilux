#include <doctest.h>

#include "core/welcome_scene.h"

using namespace monilux;

TEST_CASE("the icon is dragged from the hidden icons onto the taskbar") {
    CHECK(welcome_scene(0).flyout == doctest::Approx(0));
    CHECK(welcome_scene(1500).flyout == doctest::Approx(1));
    CHECK_FALSE(welcome_scene(1500).moved);

    const SceneFrame drag = welcome_scene(2700);
    CHECK(drag.dragging);
    CHECK(drag.icon.x == doctest::Approx(drag.pointer.x));
    CHECK(drag.icon.y == doctest::Approx(drag.pointer.y));

    const SceneFrame after = welcome_scene(3900);
    CHECK(after.moved);
    CHECK(after.icon.y == doctest::Approx(kSceneOnTaskbar.y));
    CHECK(after.landed == doctest::Approx(1));
}

TEST_CASE("the picture starts over") {
    CHECK(welcome_scene(kSceneLoopMs + 2700).icon.y == doctest::Approx(welcome_scene(2700).icon.y));
    CHECK_FALSE(welcome_scene(kSceneLoopMs).moved);
}

TEST_CASE("everything stays inside the picture") {
    for (std::uint32_t at = 0; at < kSceneLoopMs; at += 16) {
        const SceneFrame frame = welcome_scene(at);
        CHECK(frame.pointer.x >= 0);
        CHECK(frame.pointer.x <= kSceneWidth);
        CHECK(frame.pointer.y >= 0);
        CHECK(frame.pointer.y <= kSceneHeight);
    }
}
