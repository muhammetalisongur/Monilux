#pragma once

#include "core/settings.h"

namespace monilux {

// %APPDATA%\Monilux\settings.ini. An unreadable file is kept as settings.bad.ini.
Settings load_settings();
bool save_settings(const Settings& settings);

bool taskbar_is_light();
bool apps_are_light();

}  // namespace monilux

namespace monilux {

// HKCU Run entry of this executable.
bool autostart_enabled();
void set_autostart(bool enabled);

}  // namespace monilux
