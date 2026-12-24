#include "core/welcome_scene.h"

#include <algorithm>

namespace monilux {
namespace {

constexpr ScenePoint kStart{300, 120};

// Progress of the stretch from `from` to `to` milliseconds, slow at both ends.
float span(std::uint32_t at, std::uint32_t from, std::uint32_t to) {
    const float t = std::clamp((static_cast<float>(at) - from) / static_cast<float>(to - from), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

ScenePoint between(ScenePoint a, ScenePoint b, float t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; }

}  // namespace

SceneFrame welcome_scene(std::uint32_t at_ms) {
    const std::uint32_t at = at_ms % kSceneLoopMs;
    SceneFrame frame;
    frame.icon = kSceneInFlyout;
    // 0.0 s to the arrow, click; 1.1 s to the icon; 2.0 s drag down; 3.3 s dropped.
    if (at < 1100) {
        frame.pointer = between(kStart, kSceneArrow, span(at, 100, 800));
    } else if (at < 2100) {
        frame.pointer = between(kSceneArrow, kSceneInFlyout, span(at, 1200, 1900));
    } else if (at < 3300) {
        frame.pointer = between(kSceneInFlyout, kSceneOnTaskbar, span(at, 2200, 3200));
    } else {
        frame.pointer = between(kSceneOnTaskbar, kStart, span(at, 3600, 4500));
    }
    frame.flyout = span(at, 900, 1150) * (1 - span(at, 3400, 3650));
    frame.dragging = at >= 2100 && at < 3300;
    frame.moved = at >= 3300;
    if (frame.dragging) frame.icon = frame.pointer;
    if (frame.moved) frame.icon = kSceneOnTaskbar;
    const bool click = at >= 800 && at < 950;
    frame.pressed = click || frame.dragging ? 1.0f : 0.0f;
    frame.landed = span(at, 3300, 3500) * (1 - span(at, 4200, 4700));
    return frame;
}

}  // namespace monilux
