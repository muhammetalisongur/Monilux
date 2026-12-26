#pragma once

#include <string>

#include "core/settings.h"

namespace monilux {

// %APPDATA%\Monilux\settings.ini. An unreadable file is kept as settings.bad.ini.
Settings load_settings();
bool save_settings(const Settings& settings);
void backup_settings();  // to settings.bak.ini

// Time since the last key or mouse movement, and whether something (a video, a call) keeps
// the display on.
unsigned long long idle_milliseconds();
bool display_in_use();

std::string windows_version();  // "10.0.26100"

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
