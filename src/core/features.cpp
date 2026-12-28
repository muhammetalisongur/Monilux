#include "core/features.h"

namespace monilux {
namespace {

constexpr char kSection[] = "features";
using F = Feature;
using G = FeatureGroup;

constexpr FeatureInfo kFeatures[] = {
    {F::schedule, G::application, "schedule", "schedule_auto", L'\uE787'},
    {F::night_light, G::application, "night_light", "night_light", L'\uE708'},
    {F::theme, G::application, "theme", "theme", L'\uE790'},
    {F::wallpaper, G::application, "wallpaper", "wallpaper", L'\uE91B', F::theme},
    {F::accent, G::application, "accent", "accent", L'\uE771', F::theme},
    {F::pointers, G::application, "pointers", "pointers", L'\uE962', F::theme},
    {F::profiles, G::application, "profiles", "page_profiles", L'\uE734'},
    {F::attached, G::application, "attached", "attached", L'\uE88E', F::profiles},
    {F::game, G::application, "game", "game", L'\uE7FC', F::profiles},
    {F::battery, G::application, "battery", "battery", L'\uE83F', F::profiles},
    {F::awake, G::application, "awake", "awake", L'\uE7F4'},
    {F::present, G::application, "present", "present", L'\uE786'},
    {F::cleaning, G::application, "cleaning", "cleaning", L'\uE75C'},
    {F::group, G::application, "group", "group", L'\uE71B'},
    {F::match, G::application, "match", "match", L'\uE793'},
    {F::dimming, G::application, "dimming", "dimming", L'\uEC8A'},
    {F::shortcuts, G::application, "shortcuts", "shortcuts", L'\uE765'},
    {F::input, G::application, "input", "input", L'\uE7F4'},
    {F::contrast, G::application, "contrast", "contrast", L'\uE7A1'},
    {F::volume, G::application, "volume", "volume", L'\uE767'},
    {F::power, G::application, "power", "feature_power", L'\uE7E8'},
    {F::light_sensor, G::application, "light_sensor", "light_auto", L'\uE793'},
    {F::commands, G::application, "commands", "command_line", L'\uE756'},

    {F::panel_profiles, G::panel, "panel_profiles", "page_profiles", 0, F::profiles},
    {F::panel_dimming, G::panel, "panel_dimming", "dimming", 0, F::dimming},
    {F::panel_contrast, G::panel, "panel_contrast", "contrast", 0, F::contrast},
    {F::panel_volume, G::panel, "panel_volume", "volume", 0, F::volume},
    {F::panel_input, G::panel, "panel_input", "input", 0, F::input},
    {F::panel_power, G::panel, "panel_power", "panel_power", 0, F::power},
    {F::panel_screens_off, G::panel, "panel_screens_off", "screens_off", 0, F::power},
    {F::panel_theme, G::panel, "panel_theme", "toggle_theme", 0, F::theme},
    {F::panel_night, G::panel, "panel_night", "night_light", 0, F::night_light},
    {F::panel_link, G::panel, "panel_link", "linked", 0},
    {F::panel_focus, G::panel, "panel_focus", "focus_mode", 0},
    {F::panel_present, G::panel, "panel_present", "present", 0, F::present, false},
    {F::panel_sound, G::panel, "panel_sound", "sound_all", 0, F::volume, false},
    {F::panel_settings, G::panel, "panel_settings", "settings", 0},
    {F::panel_order, G::panel, "panel_order", "order_panel", 0, std::nullopt, false},
    {F::panel_hold, G::panel, "panel_hold", "pause_schedule", 0, F::schedule},
    {F::panel_undo, G::panel, "panel_undo", "undo_level", 0, std::nullopt, false},

    {F::menu_night, G::menu, "menu_night", "not_tonight", 0, F::night_light},
    {F::menu_pause, G::menu, "menu_pause", "pause_schedule", 0, F::schedule},
    {F::menu_focus, G::menu, "menu_focus", "focus_mode", 0},
    {F::menu_present, G::menu, "menu_present", "present", 0, F::present},
    {F::menu_cleaning, G::menu, "menu_cleaning", "cleaning", 0, F::cleaning},
    {F::menu_awake, G::menu, "menu_awake", "awake", 0, F::awake},
    {F::menu_refresh, G::menu, "menu_refresh", "read_again", 0},
    {F::menu_profiles, G::menu, "menu_profiles", "page_profiles", 0, F::profiles},
};

}  // namespace

std::span<const FeatureInfo> all_features() { return kFeatures; }

const FeatureInfo& feature_info(Feature feature) {
    for (const FeatureInfo& info : kFeatures) {
        if (info.feature == feature) return info;
    }
    return kFeatures[0];  // not reached: a test checks that every feature is listed
}

// What stands in two places, or on a page of its own, is explained with the same words.
std::string feature_about(const FeatureInfo& info) {
    switch (info.feature) {
    case F::match: return "match_detail";
    case F::panel_dimming: return "about_dimming";
    case F::panel_sound: return "sound_all_detail";
    case F::panel_order: return "order_panel_detail";
    case F::menu_focus: return "about_panel_focus";
    case F::menu_pause: return "about_panel_hold";
    case F::panel_present:
    case F::menu_present: return "about_present";
    case F::menu_cleaning: return "about_cleaning";
    default: return std::string("about_") + info.key;
    }
}

bool feature_on(const Settings& settings, Feature feature) {
    const FeatureInfo& info = feature_info(feature);
    if (info.parent && !feature_on(settings, *info.parent)) return false;
    return settings.get_int(kSection, info.key, info.at_first ? 1 : 0) != 0;
}

void set_feature_on(Settings& settings, Feature feature, bool on) {
    settings.set(kSection, feature_info(feature).key, on ? "1" : "0");
}

}  // namespace monilux
