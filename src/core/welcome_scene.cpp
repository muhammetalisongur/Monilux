#include "core/welcome_scene.h"

#include <algorithm>

namespace monilux {
namespace {

constexpr ScenePoint kStart{220, 150};
constexpr float kFirstLevel = 0.8f, kLowLevel = 0.2f, kLastLevel = 0.7f;
constexpr std::uint32_t kClickMs = 450;

// Progress of the stretch from `from` to `to` milliseconds, slow at both ends.
float span(std::uint32_t at, std::uint32_t from, std::uint32_t to) {
    const float t = std::clamp((static_cast<float>(at) - from) / static_cast<float>(to - from), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float mix(float a, float b, float t) { return a + (b - a) * t; }
// A hand does not move in a straight line: the path bows a little.
ScenePoint glide(ScenePoint a, ScenePoint b, float t, float bow) {
    return {mix(a.x, b.x, t), mix(a.y, b.y, t) - bow * 4 * t * (1 - t)};
}
ScenePoint knob(float level) { return {mix(kSliderLeft, kSliderRight, level), kSliderY}; }

}  // namespace

SceneFrame welcome_scene(std::uint32_t at_ms) {
    const std::uint32_t at = at_ms % kSceneLoopMs;
    SceneFrame frame;
    frame.level = at < 6000 ? kFirstLevel
                  : at < 7200 ? mix(kFirstLevel, kLowLevel, span(at, 6000, 7100))
                              : mix(kLowLevel, kLastLevel, span(at, 7400, 8300));
    // The picture ends where it began.
    if (at >= 9200) frame.level = mix(kLastLevel, kFirstLevel, span(at, 9200, 9800));

    if (at < 1000) {  // to the arrow
        frame.pointer = glide(kStart, kSceneArrow, span(at, 200, 950), 18);
    } else if (at < 2100) {  // to our icon among the hidden ones
        frame.pointer = glide(kSceneArrow, kSceneInPopup, span(at, 1350, 2000), 10);
    } else if (at < 3500) {  // drag it down
        frame.pointer = glide(kSceneInPopup, kSceneOnTaskbar, span(at, 2350, 3350), -22);
    } else if (at < 5300) {  // rest, then click it
        frame.pointer = kSceneOnTaskbar;
    } else if (at < 6000) {  // to the knob
        frame.pointer = glide(kSceneOnTaskbar, knob(kFirstLevel), span(at, 5350, 5950), 14);
    } else if (at < 8400) {  // drag it
        frame.pointer = knob(frame.level);
    } else {
        frame.pointer = glide(knob(kLastLevel), kStart, span(at, 8900, 9700), 20);
    }

    const auto clicked = [&](std::uint32_t when, ScenePoint where) {
        if (at >= when && at < when + kClickMs) {
            frame.ripple = static_cast<float>(at - when) / kClickMs;
            frame.click = where;
        }
    };
    clicked(1000, kSceneArrow);
    clicked(4400, kSceneOnTaskbar);
    clicked(8600, kStart);  // outside: the window closes

    frame.popup = span(at, 1050, 1350) * (1 - span(at, 3550, 3850));
    frame.flyout = span(at, 4500, 4950) * (1 - span(at, 8650, 8950));
    frame.dragging = at >= 2200 && at < 3450;
    frame.moved = at >= 3450 && at < 9600;
    frame.icon = frame.dragging ? frame.pointer : frame.moved ? kSceneOnTaskbar : kSceneInPopup;
    const bool click = (at >= 1000 && at < 1150) || (at >= 4400 && at < 4550) || (at >= 8600 && at < 8750);
    const bool sliding = at >= 6000 && at < 8350;
    frame.pressed = click || frame.dragging || sliding ? 1.0f : 0.0f;
    frame.landed = span(at, 3450, 3650) * (1 - span(at, 4000, 4400));
    frame.step = at < 2100 ? 0 : at < 4300 ? 1 : at < 9300 ? 2 : 0;
    return frame;
}

}  // namespace monilux
