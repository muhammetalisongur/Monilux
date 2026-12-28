#include "core/welcome_scene.h"

#include <algorithm>

#include "core/flyout_layout.h"

namespace monilux {
namespace {

constexpr ScenePoint kStart{100, 170};
constexpr float kFirstLevel = 0.8f, kWheeled = 0.4f, kLowLevel = 0.2f, kLastLevel = 0.9f;
constexpr std::uint32_t kClickMs = 450, kNotches[] = {4500, 4900, 5300, 5700};
constexpr std::uint32_t kStepStart[kSceneSteps] = {0, 2100, 4200, 6400};
constexpr std::uint32_t kStepStill[kSceneSteps] = {1800, 3800, 5000, 7200};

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
const RowShapes& two_monitors() {
    static const RowShapes rows(2);
    return rows;
}

float level_at(std::uint32_t at) {
    if (at < 8000) {  // one step for each notch of the wheel
        float level = kFirstLevel;
        for (const std::uint32_t notch : kNotches) level -= (kFirstLevel - kWheeled) / 4 * span(at, notch, notch + 160);
        return level;
    }
    if (at < 9100) return mix(kWheeled, kLowLevel, span(at, 8000, 8900));
    if (at < 11300) return mix(kLowLevel, kLastLevel, span(at, 9100, 10100));
    return mix(kLastLevel, kFirstLevel, span(at, 11300, 11800));  // ends where it began
}

}  // namespace

ScenePoint scene_panel() {
    return {kSceneWidth - kPanelGap - kPanelScale * flyout::kWidth, kTaskbarTop - kPanelGap - kPanelScale * flyout_height(two_monitors(), 0)};
}

ScenePoint scene_knob(float level) {
    const Rect area = slider_rect(two_monitors(), 0);
    const ScenePoint corner = scene_panel();
    return {corner.x + kPanelScale * mix(static_cast<float>(thumb_x(0, false)), static_cast<float>(thumb_x(100, false)), level),
            corner.y + kPanelScale * static_cast<float>(area.top + area.bottom) / 2};
}

std::uint32_t scene_step_start(int step) { return kStepStart[std::clamp(step, 0, kSceneSteps - 1)]; }
std::uint32_t scene_step_still(int step) { return kStepStill[std::clamp(step, 0, kSceneSteps - 1)]; }

SceneFrame welcome_scene(std::uint32_t at_ms) {
    const std::uint32_t at = at_ms % kSceneLoopMs;
    SceneFrame frame;
    frame.level = level_at(at);
    // It goes back with the window closed, unseen.
    frame.other = at < 8000 ? frame.level : mix(kWheeled, kFirstLevel, span(at, 11450, 11800));

    if (at < 1000) {  // to the arrow
        frame.pointer = glide(kStart, kSceneArrow, span(at, 200, 950), 18);
    } else if (at < 2100) {  // to our icon among the hidden ones
        frame.pointer = glide(kSceneArrow, kSceneInPopup, span(at, 1350, 2000), 10);
    } else if (at < 3500) {  // drag it out
        frame.pointer = glide(kSceneInPopup, kSceneOnTaskbar, span(at, 2350, 3350), 16);
    } else if (at < 7300) {  // rest on it: wheel, then click
        frame.pointer = kSceneOnTaskbar;
    } else if (at < 8000) {  // to the knob
        frame.pointer = glide(kSceneOnTaskbar, scene_knob(kWheeled), span(at, 7300, 7900), 14);
    } else if (at < 10200) {  // drag it
        frame.pointer = scene_knob(frame.level);
    } else {
        frame.pointer = glide(scene_knob(kLastLevel), kStart, span(at, 10300, 11100), 20);
    }

    const auto clicked = [&](std::uint32_t when, ScenePoint where) {
        if (at >= when && at < when + kClickMs) {
            frame.ripple = static_cast<float>(at - when) / kClickMs;
            frame.click = where;
        }
    };
    clicked(1000, kSceneArrow);
    clicked(6400, kSceneOnTaskbar);
    clicked(11100, kStart);  // outside: the window closes

    frame.popup = span(at, 1050, 1350) * (1 - span(at, 3550, 3850));
    frame.room = span(at, 2900, 3300) * (1 - span(at, 11600, 11900));
    frame.wheel = span(at, 4200, 4450) * (1 - span(at, 6100, 6350));
    frame.flyout = span(at, 6450, 6900) * (1 - span(at, 11150, 11450));
    frame.dragging = at >= 2200 && at < 3450;
    frame.moved = at >= 3450 && at < 11600;
    frame.icon = frame.dragging ? frame.pointer : frame.moved ? kSceneOnTaskbar : kSceneInPopup;
    const bool click = (at >= 1000 && at < 1150) || (at >= 6400 && at < 6550) || (at >= 11100 && at < 11250);
    const bool sliding = at >= 8000 && at < 10150;
    frame.pressed = click || frame.dragging || sliding ? 1.0f : 0.0f;
    frame.landed = span(at, 3450, 3650) * (1 - span(at, 3950, 4300));
    if (at < 11700) {  // the last moments already lead back to the first step
        while (frame.step + 1 < kSceneSteps && at >= kStepStart[frame.step + 1]) ++frame.step;
    }
    return frame;
}

}  // namespace monilux
