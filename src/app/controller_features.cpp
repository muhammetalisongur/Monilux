// The Features page: every part of Monilux, of its panel and of its menu can be turned off.
#include "app/controller.h"

#include "app/language.h"
#include "platform/system.h"

namespace monilux {

void Controller::features_page(std::vector<Item>& items) {
    const auto row = [this](const FeatureInfo& info) {
        Item item;
        item.kind = Item::Kind::toggle;
        item.id = L"feature." + widen(info.key);
        item.label = tr(info.label);
        item.icon = info.icon;
        item.detail = tr(feature_about(info).c_str());
        item.on = has(info.feature);
        item.toggled = [this, feature = info.feature](bool on) {
            set_feature_on(settings_, feature, on);
            save_settings(settings_);
            features_changed();
        };
        return item;
    };
    Item note;
    note.id = L"features.note";
    note.label = tr("features_note");
    items.push_back(note);
    const auto heading = [&](const wchar_t* id, const char* label) {
        Item item;
        item.kind = Item::Kind::heading;
        item.id = id;
        item.label = tr(label);
        items.push_back(item);
    };

    // A card for each place, with how many of its parts are on.
    // Dragging the cards is chosen beside the order of the monitors.
    const auto listed = [this](const FeatureInfo& info, FeatureGroup group) {
        return info.group == group && info.feature != Feature::panel_order && (!info.parent || has(*info.parent)) && feature_possible(info.feature);
    };
    const auto parts = [&](FeatureGroup group, const wchar_t* id, const char* label, wchar_t icon) {
        int all = 0, on = 0;
        for (const FeatureInfo& info : all_features()) {
            if (!listed(info, group)) continue;
            ++all;
            on += has(info.feature);
        }
        const bool shown = group == FeatureGroup::panel || group == FeatureGroup::menu;
        const std::wstring count = std::to_wstring(on) + L" / " + std::to_wstring(all) + (shown ? L" " + tr("parts_shown") : L"");
        if (!section(items, id, tr(label), count, icon)) return;
        const std::size_t from = items.size();
        for (const FeatureInfo& info : all_features()) {
            if (listed(info, group)) items.push_back(row(info));
        }
        join(items, from);
    };
    heading(L"h.visible", "features_visible");
    parts(FeatureGroup::panel, L"fold.panel", "panel_parts", L'\uE9E9');
    parts(FeatureGroup::menu, L"fold.menu", "menu_parts", L'\uE700');

    // In the order and with the names and pictures of the pages.
    heading(L"h.parts", "features_parts");
    parts(FeatureGroup::monitors, L"fold.parts.monitors", "page_monitors", L'\uE7F4');
    parts(FeatureGroup::day, L"fold.parts.day", "day_night", L'\uE706');
    parts(FeatureGroup::profiles, L"fold.parts.profiles", "page_profiles", L'\uE734');
    parts(FeatureGroup::keys, L"fold.parts.keys", "page_keys", L'\uE765');
    parts(FeatureGroup::comfort, L"fold.parts.comfort", "comfort", L'\uE713');
}

// What was turned off lets go of everything it holds; what was turned on starts at once.
void Controller::features_changed() {
    if (!has(Feature::profiles)) {
        restore_held();
        wake_profile_screens();
        active_profile_ = 0;
    }
    if (!has(Feature::power)) wake_profile_screens();
    if (!has(Feature::dimming)) shades_.clear();
    refresh();  // monitors that are only darkened come or go
    sync_shades();
    if (!has(Feature::present)) set_presenting(false);
    if (!has(Feature::schedule)) {
        cancel_ramp();
        end_hold();
    }
    if (!has(Feature::battery) && battery_profile_) restore_held();
    use_battery_profile();
    watch_room_light();
    watch_attached();
    update_awake();
    apply_key_settings();
    sync_sound_share();
    watch_programs();
    release_night();
    release_wallpaper();
    run_schedule();
    apply_looks();
    sync_warmth();
    flyout_.update(rows(), linked());
}

}  // namespace monilux
