#include "core/features.h"

namespace monilux {
namespace {

constexpr char kSection[] = "features";
using F = Feature;
using G = FeatureGroup;

constexpr FeatureInfo kFeatures[] = {
    {F::schedule, G::application, "schedule", "page_sun", L'\uE787'},
    {F::theme, G::application, "theme", "theme", L'\uE790'},
    {F::wallpaper, G::application, "wallpaper", "wallpaper", L'\uE91B', F::theme},
    {F::night_light, G::application, "night_light", "night_light", L'\uE708'},
    {F::profiles, G::application, "profiles", "page_profiles", L'\uE734'},
    {F::shortcuts, G::application, "shortcuts", "shortcuts", L'\uE765'},
    {F::power, G::application, "power", "feature_power", L'\uE7E8'},
    {F::dimming, G::application, "dimming", "dimming", L'\uEC8A'},
    {F::contrast, G::application, "contrast", "contrast", L'\uE7A1'},
    {F::volume, G::application, "volume", "volume", L'\uE767'},
    {F::input, G::application, "input", "input", L'\uE7F4'},
    {F::match, G::application, "match", "match", L'\uE793'},
    {F::group, G::application, "group", "group", L'\uE71B'},
    {F::light_sensor, G::application, "light_sensor", "light_auto", L'\uE793'},
    {F::game, G::application, "game", "game", L'\uE7FC', F::profiles},
    {F::attached, G::application, "attached", "attached", L'\uE88E', F::profiles},
    {F::battery, G::application, "battery", "battery", L'\uE83F', F::profiles},
    {F::awake, G::application, "awake", "awake", L'\uE7F4'},
    {F::present, G::application, "present", "present", L'\uE786'},
    {F::cleaning, G::application, "cleaning", "cleaning", L'\uE75C'},
    {F::commands, G::application, "commands", "command_line", L'\uE756'},

    {F::panel_profiles, G::panel, "panel_profiles", "page_profiles", 0, F::profiles},
    {F::panel_dimming, G::panel, "panel_dimming", "dimming", 0, F::dimming},
    {F::panel_contrast, G::panel, "panel_contrast", "contrast", 0, F::contrast},
    {F::panel_volume, G::panel, "panel_volume", "volume", 0, F::volume},
    {F::panel_input, G::panel, "panel_input", "input", 0, F::input},
    {F::panel_power, G::panel, "panel_power", "panel_power", 0, F::power},
    {F::panel_screens_off, G::panel, "panel_screens_off", "screens_off", 0, F::power},
    {F::panel_theme, G::panel, "panel_theme", "toggle_theme", 0, F::theme},
    {F::panel_refresh, G::panel, "panel_refresh", "read_again", 0},
    {F::panel_link, G::panel, "panel_link", "linked", 0},
    {F::panel_settings, G::panel, "panel_settings", "settings", 0},
    {F::panel_order, G::panel, "panel_order", "panel_order", 0},
    {F::panel_hold, G::panel, "panel_hold", "pause_schedule", 0, F::schedule},
    {F::panel_undo, G::panel, "panel_undo", "undo_level", 0},

    {F::menu_night, G::menu, "menu_night", "not_tonight", 0, F::night_light},
    {F::menu_pause, G::menu, "menu_pause", "pause_schedule", 0, F::schedule},
    {F::menu_focus, G::menu, "menu_focus", "focus_mode", 0},
    {F::menu_present, G::menu, "menu_present", "present", 0, F::present},
    {F::menu_cleaning, G::menu, "menu_cleaning", "cleaning", 0, F::cleaning},
    {F::menu_awake, G::menu, "menu_awake", "awake", 0, F::awake},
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

bool feature_on(const Settings& settings, Feature feature) {
    const FeatureInfo& info = feature_info(feature);
    if (info.parent && !feature_on(settings, *info.parent)) return false;
    return settings.get_int(kSection, info.key, 1) != 0;
}

void set_feature_on(Settings& settings, Feature feature, bool on) {
    settings.set(kSection, feature_info(feature).key, on ? "1" : "0");
}

}  // namespace monilux
