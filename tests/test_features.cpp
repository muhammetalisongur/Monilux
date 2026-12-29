#include <doctest.h>

#include <set>
#include <string>

#include "core/features.h"

using namespace monilux;

TEST_CASE("every feature is listed once, with a key of its own") {
    std::set<std::string> keys;
    std::set<Feature> found;
    for (const FeatureInfo& info : all_features()) {
        keys.insert(info.key);
        found.insert(info.feature);
        CHECK(&feature_info(info.feature) == &info);
        CHECK((info.icon != 0) == (info.group != FeatureGroup::panel && info.group != FeatureGroup::menu));
    }
    for (const FeatureInfo& info : all_features()) {  // on a card with what it belongs to
        if (info.parent && info.icon) CHECK(info.group == feature_info(*info.parent).group);
    }
    CHECK(keys.size() == all_features().size());
    CHECK(found.size() == static_cast<std::size_t>(Feature::menu_profiles) + 1);
}

TEST_CASE("everything but dragging the cards and three buttons is on until it is turned off, each by itself") {
    Settings settings;
    for (const FeatureInfo& info : all_features()) {
        const bool off = info.feature == Feature::panel_order || info.feature == Feature::panel_present || info.feature == Feature::panel_sound ||
                         info.feature == Feature::panel_undo;
        CHECK(feature_on(settings, info.feature) != off);
    }
    set_feature_on(settings, Feature::volume, false);
    CHECK_FALSE(feature_on(settings, Feature::volume));
    CHECK(feature_on(settings, Feature::contrast));
    set_feature_on(settings, Feature::volume, true);
    CHECK(feature_on(settings, Feature::volume));
    set_feature_on(settings, Feature::panel_order, true);
    CHECK(feature_on(settings, Feature::panel_order));
}

TEST_CASE("nothing turns a screen off when that is turned off") {
    Settings settings;
    set_feature_on(settings, Feature::power, false);
    CHECK_FALSE(feature_on(settings, Feature::panel_power));
    CHECK_FALSE(feature_on(settings, Feature::panel_screens_off));
}

TEST_CASE("a part goes with what it belongs to and comes back as it was") {
    Settings settings;
    set_feature_on(settings, Feature::menu_profiles, false);
    set_feature_on(settings, Feature::profiles, false);
    CHECK_FALSE(feature_on(settings, Feature::panel_profiles));
    set_feature_on(settings, Feature::profiles, true);
    CHECK(feature_on(settings, Feature::panel_profiles));
    CHECK_FALSE(feature_on(settings, Feature::menu_profiles));
}
