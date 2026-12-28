#pragma once

#include <cstdint>

namespace monilux {

// The looping picture of the welcome window: the corner of a taskbar, where a pointer opens the
// hidden tray icons, drags ours out, turns the wheel over it, clicks it and moves a slider.
// Positions are in the picture's own units.
inline constexpr float kSceneWidth = 472, kSceneHeight = 330;
inline constexpr std::uint32_t kSceneLoopMs = 12000;

struct ScenePoint {
    float x = 0, y = 0;
};

inline constexpr ScenePoint kSceneArrow{268, 306};     // the ^ of the taskbar
inline constexpr ScenePoint kSceneInPopup{312, 252};   // our icon while hidden
inline constexpr ScenePoint kSceneOnTaskbar{268, 306};  // where it is dropped; ^ makes room

// The brightness window with two monitors, a little smaller than it is: its corner while it is open
// and the middle of its first slider, by the measures of the real one.
inline constexpr float kPanelScale = 0.8f, kPanelGap = 10, kTaskbarTop = 282;
ScenePoint scene_panel();
ScenePoint scene_knob(float level);

struct SceneFrame {
    ScenePoint pointer;
    ScenePoint icon;
    ScenePoint click;    // where the last click was
    float ripple = -1;   // 0 .. 1 while its ring spreads, -1 otherwise
    float popup = 0;     // hidden icons: 0 closed .. 1 open
    float room = 0;      // 0 .. 1: how far the ^ has moved aside
    float wheel = 0;     // 0 .. 1: the wheel is being turned, with the tooltip
    float flyout = 0;    // the brightness window: 0 closed .. 1 open
    float level = 0.8f;  // of the screen, 0 .. 1
    float other = 0.8f;  // of the second monitor: the wheel moves both, a slider only its own
    float pressed = 0;   // 1 while the button is down
    float landed = 0;    // 0 .. 1 glow after the drop
    bool dragging = false;
    bool moved = false;  // the icon sits on the taskbar
    int step = 0;        // which caption: 0 find it, 1 drag it, 2 wheel, 3 click
};

SceneFrame welcome_scene(std::uint32_t at_ms);

inline constexpr int kSceneSteps = 4;
// Where a caption's part of the loop begins, and a frame that shows it when nothing moves.
std::uint32_t scene_step_start(int step);
std::uint32_t scene_step_still(int step);

}  // namespace monilux
