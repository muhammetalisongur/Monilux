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
int add_profile(Settings& settings);  // the new id; ids are never used twice
void remove_profile(Settings& settings, int id);

// What a profile does to one monitor. Whatever is not set is left as it is.
struct ProfileMonitor {
    bool off = false;
    std::optional<int> level, contrast, volume, input;
    bool touches() const { return off || level || contrast || volume || input; }
};

ProfileMonitor profile_monitor(const Settings& settings, int id, const std::string& monitor);
void set_profile_monitor(Settings& settings, int id, const std::string& monitor, const ProfileMonitor& wanted);

// Saved means applying it would do something, or it was saved by an earlier version.
bool profile_has_content(const Settings& settings, int id);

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

}  // namespace monilux
