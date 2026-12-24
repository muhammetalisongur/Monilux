#pragma once

#include <cstdint>

namespace monilux {

// The looping picture of the welcome window: a pointer opens the hidden tray icons, drags ours
// onto the taskbar, clicks it and moves the brightness slider. Positions are in the picture's
// own units.
inline constexpr float kSceneWidth = 472, kSceneHeight = 290;
inline constexpr std::uint32_t kSceneLoopMs = 10000;

struct ScenePoint {
    float x = 0, y = 0;
};

inline constexpr ScenePoint kSceneArrow{318, 266};        // the ^ of the taskbar
inline constexpr ScenePoint kSceneInPopup{338, 208};      // our icon while hidden
inline constexpr ScenePoint kSceneOnTaskbar{348, 266};    // where it is dropped
inline constexpr float kSliderLeft = 296, kSliderRight = 440, kSliderY = 160;  // first slider

struct SceneFrame {
    ScenePoint pointer;
    ScenePoint icon;
    ScenePoint click;    // where the last click was
    float ripple = -1;   // 0 .. 1 while its ring spreads, -1 otherwise
    float popup = 0;     // hidden icons: 0 closed .. 1 open
    float flyout = 0;    // the brightness window: 0 closed .. 1 open
    float level = 0.8f;  // of the screen, 0 .. 1
    float pressed = 0;   // 1 while the button is down
    float landed = 0;    // 0 .. 1 glow after the drop
    bool dragging = false;
    bool moved = false;  // the icon sits on the taskbar
    int step = 0;        // which caption: 0 find it, 1 drag it, 2 use it
};

SceneFrame welcome_scene(std::uint32_t at_ms);

}  // namespace monilux
