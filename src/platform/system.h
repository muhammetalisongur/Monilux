#pragma once

#include "core/settings.h"

namespace monilux {

// %APPDATA%\Monilux\settings.ini. An unreadable file is kept as settings.bad.ini.
Settings load_settings();
bool save_settings(const Settings& settings);

bool taskbar_is_light();
bool apps_are_light();

// A full-screen application or a presentation is in front.
bool full_screen_in_front();

}  // namespace monilux

namespace monilux {

// HKCU Run entry of this executable.
bool autostart_enabled();
void set_autostart(bool enabled);

// A full-screen application or a presentation is in front.
bool full_screen_in_front();

}  // namespace monilux
