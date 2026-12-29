#pragma once

#include <optional>
#include <span>
#include <string>

#include "core/settings.h"

namespace monilux {

// Everything the user can turn off as a whole. What is off is gone from the settings, the
// panel and the menu and does nothing in the background; its own settings are kept.
enum class Feature {
    // parts of the application
    schedule, theme, wallpaper, accent, pointers, night_light, profiles, shortcuts, power, dimming, contrast, volume, input, match, group, game,
    light_sensor, battery, awake, present, cleaning, attached, commands,
    // what the brightness panel shows
    panel_profiles, panel_dimming, panel_contrast, panel_volume, panel_input, panel_power,
    panel_screens_off, panel_theme, panel_link, panel_settings, panel_order, panel_undo, panel_hold,
    panel_focus, panel_present, panel_sound, panel_night,
    // what the tray menu shows; opening, the settings and leaving are always there
    menu_night, menu_pause, menu_focus, menu_present, menu_cleaning, menu_awake, menu_refresh, menu_profiles,
};

// The parts of the application by the page they are found on, then what the panel and the menu show.
enum class FeatureGroup { monitors, day, profiles, keys, comfort, panel, menu };

struct FeatureInfo {
    Feature feature;
    FeatureGroup group;
    const char* key;    // in the [features] section
    const char* label;  // a string key
    wchar_t icon;       // of a row on the page, 0 for the parts of the panel and the menu
    std::optional<Feature> parent = std::nullopt;  // without it this one has nothing to show
    bool at_first = true;                          // on until the user decides
};

std::span<const FeatureInfo> all_features();  // in the order they are shown
const FeatureInfo& feature_info(Feature feature);
std::string feature_about(const FeatureInfo& info);  // the string key of what it is for

// As it is at first unless changed; off with its parent.
bool feature_on(const Settings& settings, Feature feature);
void set_feature_on(Settings& settings, Feature feature, bool on);

}  // namespace monilux
