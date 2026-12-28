#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/settings.h"

namespace monilux {

// The named sets the user can switch to. A new installation has three empty ones.
std::vector<int> profile_ids(const Settings& settings);
std::string profile_section(int id);
int add_profile(Settings& settings);
// For the name of one without a name: "Profile 2". The smallest that was free when it was added.
int profile_number(const Settings& settings, int id);  // the new id; ids are never used twice
void remove_profile(Settings& settings, int id);

// What a profile does to one monitor. Whatever is not set is left as it is.
struct ProfileMonitor {
    bool off = false;
    std::optional<int> level, contrast, volume, input;
    std::optional<int> shade;  // extra dimming, only with a level of 0 %
    bool touches() const { return off || level || contrast || volume || input; }
};

ProfileMonitor profile_monitor(const Settings& settings, int id, const std::string& monitor);
void set_profile_monitor(Settings& settings, int id, const std::string& monitor, const ProfileMonitor& wanted);

// Saved means applying it would do something.
bool profile_has_content(const Settings& settings, int id);

// What has to come back after a temporary profile: only what it changes.
ProfileMonitor values_to_return(const ProfileMonitor& wanted, const ProfileMonitor& now);
// A second temporary profile still goes back to the state before the first.
void keep_first(ProfileMonitor& kept, const ProfileMonitor& later);

// Which monitors to switch off and on. `wanted_off` is what should be off from now on.
struct PowerPlan {
    std::vector<std::wstring> sleep, wake, off_after;
};
PowerPlan power_plan(const std::vector<std::wstring>& connected, const std::vector<std::wstring>& wanted_off,
                     const std::vector<std::wstring>& off_before);

// Taskbar, task switcher, Start and search come to the front on the way to something else:
// they do not end the program that was in front.
bool passing_window(std::wstring_view window_class, std::wstring_view program);

// A key has one job: taken from whatever else had it.
void release_key(Settings& settings, std::string_view binding);

// One screen always stays on: without it there is nothing to turn the others back on with.
std::vector<bool> keep_one_on(std::vector<bool> off);

// The picture of a profile: its own choice, or one that fits its place in the list.
inline constexpr int kProfileIcons = 10;
int profile_icon(const Settings& settings, int id);  // 0 .. kProfileIcons - 1
wchar_t profile_glyph(int icon);                     // its symbol in the Windows icon font

// Programs, by file name without regard to case, that bring a profile up while in front.
std::vector<std::string> profile_apps(const Settings& settings, int id);
void add_profile_app(Settings& settings, int id, std::string_view program);
void remove_profile_app(Settings& settings, int id, std::string_view program);
std::optional<int> profile_for_app(const Settings& settings, std::string_view program);
bool any_profile_apps(const Settings& settings);
// The monitors, by id, that bring a profile up once they are the ones attached. A set has one
// profile: given to another it moves there. Empty: none.
std::vector<std::string> monitor_set(std::vector<std::string> ids);  // in order, each once
std::vector<std::string> profile_set(const Settings& settings, int id);
void set_profile_set(Settings& settings, int id, const std::vector<std::string>& monitors);
std::optional<int> profile_for_set(const Settings& settings, const std::vector<std::string>& monitors);
// Of the sets that are attached now as a whole, though perhaps among others: exactly these first,
// else the largest that has just been completed.
std::optional<int> profile_for_change(const Settings& settings, const std::vector<std::string>& before, const std::vector<std::string>& now);
bool any_profile_set(const Settings& settings);
// The set seen last, so that a change while Monilux was closed is noticed too.
std::vector<std::string> attached_set(const Settings& settings);
void set_attached_set(Settings& settings, const std::vector<std::string>& monitors);

// Brought up by a program, it changes only the screen the program is on.
bool profile_here_only(const Settings& settings, int id);
bool any_profile_here_only(const Settings& settings);

}  // namespace monilux
