#pragma once

#include <cstdint>

namespace monilux {

// The looping picture of the welcome window: a pointer opens the hidden tray icons and drags
// ours onto the taskbar. Positions are in the picture's own units.
inline constexpr float kSceneWidth = 372, kSceneHeight = 210;
inline constexpr std::uint32_t kSceneLoopMs = 4800;

struct ScenePoint {
    float x = 0, y = 0;
};

inline constexpr ScenePoint kSceneArrow{196, 188};                       // the ^ of the taskbar
inline constexpr ScenePoint kSceneInFlyout{222, 126};                    // our icon while hidden
inline constexpr ScenePoint kSceneOnTaskbar{228, 188};                   // where it is dropped

struct SceneFrame {
    ScenePoint pointer;
    ScenePoint icon;
    float flyout = 0;    // 0 closed .. 1 open
    float pressed = 0;   // 0 .. 1 while the pointer button is down
    float landed = 0;    // 0 .. 1 glow after the drop
    bool dragging = false;
    bool moved = false;  // the icon sits on the taskbar
};

SceneFrame welcome_scene(std::uint32_t at_ms);

}  // namespace monilux
