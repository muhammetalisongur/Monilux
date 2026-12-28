#pragma once

#include <windows.h>

#include <cstdint>
#include <optional>
#include <string>

#include "core/settings.h"

namespace monilux {

// %APPDATA%\Monilux\settings.ini. An unreadable file is kept as settings.bad.ini.
Settings load_settings();
bool save_settings(const Settings& settings);
bool backup_settings();  // to settings.bak.ini
std::optional<Settings> load_backup();

// A mark that outlives the program and is gone after signing out or a restart. Leaves nothing on the disk.
void set_session_mark(const std::wstring& name, bool on);
bool session_mark(const std::wstring& name);

// Time since the last key or mouse movement, and whether something (a video, a call) keeps
// the display on.
unsigned long long idle_milliseconds();
bool display_in_use();
// Turning all screens off puts such a computer to sleep (modern standby).
bool sleeps_with_its_screens();
void keep_display_on(bool on);  // until told otherwise, or this thread ends
void keep_display_on_once();    // as if the mouse had just been moved

// Tells `window` by WM_POWERBROADCAST when the screens go on or off and when Windows would turn
// them off, both also at once.
void watch_display_power(bool on, HWND window);
struct DisplayPower {
    std::optional<bool> on;
    std::optional<std::uint32_t> timeout;  // seconds without use, 0 never
};
DisplayPower read_display_power(LPARAM broadcast);

// As the clock of Windows shows it: "19:30" or "7:30 PM".
std::wstring clock_text(int minute);
bool clock_has_halves();                  // AM and PM
std::wstring half_text(bool afternoon);  // in the words of Windows

std::string windows_version();  // "10.0.26100"

bool taskbar_is_light();
// Colours of the menus Windows draws for this program. Does nothing before Windows 10 1903.
void set_dark_menus(bool dark);
bool apps_are_light();

// A full-screen application or a presentation is in front.
bool full_screen_in_front();
// One of the sounds in the Media folder of Windows by its name, or its notification sound for an
// empty one; returns at once.
bool play_sound(const std::string& name);

}  // namespace monilux

namespace monilux {

// HKCU Run entry of this executable, or the startup task of the package it runs from.
bool autostart_enabled();
void set_autostart(bool enabled);

// A full-screen application or a presentation is in front.
bool full_screen_in_front();

}  // namespace monilux
