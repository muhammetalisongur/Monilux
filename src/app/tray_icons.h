#pragma once

#include <windows.h>

#include "core/tray_style.h"

namespace monilux {

struct TrayLook {
    TrayStyle style = TrayStyle::monilux;
    bool night = false;
    bool light_taskbar = false;
    bool on_colour = false;  // on a tile of our orange: dark
    int step = kRestStep;  // knob position of the Monilux icon, 0 .. 10
    int scale = 100;    // size of a Windows glyph, in percent
    bool bright = true; // which Windows sun: long or short rays
    int angle = 0;      // turn of the Windows sun, in degrees
    bool operator==(const TrayLook&) const = default;
};

// The caller owns the icon. The Windows glyphs are drawn from the installed icon font.
HICON make_tray_icon(HINSTANCE instance, const TrayLook& look);

}  // namespace monilux
