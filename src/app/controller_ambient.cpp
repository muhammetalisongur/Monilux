// What the computer itself notices: the light in the room, and running on battery.
#include "app/controller.h"

#include <algorithm>

#include "app/language.h"
#include "core/event_log.h"
#include "core/ambient.h"
#include "platform/light_sensor.h"
#include "platform/package.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr UINT kSettleMs = 1500;     // the light has to stay for this long
constexpr UINT kBlockedMs = 60'000;  // looked at again when something else has the screens
constexpr int kDark = 30, kBright = 100;

}  // namespace

bool Controller::night_out_of_reach(Feature feature) {
    return (feature == Feature::night_light || feature == Feature::menu_night) && is_packaged();
}

bool Controller::feature_possible(Feature feature) const {
    if (night_out_of_reach(feature)) return false;
    if (feature == Feature::light_sensor) return has_light_sensor();
    if (feature == Feature::battery) return has_battery();
    return true;
}

bool Controller::light_on() const { return has(Feature::light_sensor) && settings_.get_int("light", "auto", 0) != 0; }

void Controller::watch_room_light() {
    if (!light_on()) {
        KillTimer(window_, kLightTimer);
        light_level_ = light_target_ = -1;
    }
    watch_light(light_on(), window_, kLightMessage);
}

void Controller::on_light(double lux) {
    if (!light_on()) return;
    light_lux_ = lux;
    light_target_ = light_level(lux, settings_.get_int("light", "dark", kDark), settings_.get_int("light", "bright", kBright));
    if (light_moved(light_level_, light_target_)) SetTimer(window_, kLightTimer, kSettleMs, nullptr);
    else KillTimer(window_, kLightTimer);
}

// The built-in panel is left to Windows, which follows the sensor itself.
void Controller::apply_light() {
    KillTimer(window_, kLightTimer);
    if (!light_on() || light_target_ < 0) return;
    const bool full = settings_.get_int("general", "pause_fullscreen", 1) != 0 && full_screen_in_front();
    if (full || locked_ || dimmed_ || held_ || focus_ || presenting_ || state_.monitors.empty()) {
        SetCoalescableTimer(window_, kLightTimer, kBlockedMs, nullptr, 5000);
        return;
    }
    light_level_ = light_target_;
    log_event("room light: " + std::to_string(light_level_) + " %");
    active_profile_ = 0;
    cancel_ramp();
    for (const MonitorState& monitor : state_.monitors) {
        const int now = on_scale({monitor.percent, shade_of(monitor)});
        if (!monitor.internal && now != light_level_) ramp_.push_back({monitor.id, now, light_level_});
    }
    if (ramp_.empty()) return;
    ramp_step_ = 0;
    ramp_common_ = -1;
    step_ramp();
    if (!ramp_.empty()) SetTimer(window_, kRampTimer, kRampStepMs, nullptr);
}

void Controller::light_rows(std::vector<Item>& items) {
    if (!has(Feature::light_sensor) || !has_light_sensor()) return;
    Item follow;
    follow.kind = Item::Kind::toggle;
    follow.id = L"light.auto";
    follow.label = tr("light_auto");
    follow.detail = tr("light_auto_detail");
    follow.icon = L'\uE793';
    follow.on = light_on();
    follow.toggled = [this](bool on) {
        // Two that both decide would take turns.
        if (on) settings_.set("schedule", "enabled", "0");
        store("light", "auto", on ? "1" : "0");
        cancel_ramp();
        watch_room_light();
    };
    items.push_back(follow);
    if (!follow.on) return;
    const auto end = [&](const wchar_t* id, const char* label, const char* key, int fallback) {
        Item item;
        item.kind = Item::Kind::slider;
        item.id = id;
        item.label = tr(label);
        item.joined = true;
        item.level = std::clamp(settings_.get_int("light", key, fallback), 0, 100);
        item.changed = [this, key = std::string(key)](int percent) {
            store("light", key, std::to_string(percent));
            light_level_ = -1;  // seen at once
            if (light_target_ >= 0) on_light(light_lux_);
        };
        items.push_back(item);
    };
    end(L"light.dark", "light_dark", "dark", kDark);
    end(L"light.bright", "light_bright", "bright", kBright);
}

// The chosen profile holds for as long as the computer runs on battery.
void Controller::on_power() {
    const bool battery = on_battery();
    if (battery == on_battery_) return;
    on_battery_ = battery_wanted_ = battery;
    log_event(battery ? "on battery" : "plugged in");
    if (battery) use_battery_profile();
    else if (battery_profile_) restore_held();
}

void Controller::use_battery_profile() {
    const int id = settings_.get_int("battery", "profile", 0);
    if (!battery_wanted_ || battery_profile_ || app_profile_ || locked_ || presenting_ || !has(Feature::battery) || id <= 0) return;
    if (!has(Feature::profiles) || !profile_saved(id)) return;
    battery_profile_ = id;
    apply_profile(id, true);
}

void Controller::battery_row(std::vector<Item>& items) {
    const auto ids = saved_profiles();
    if (!has(Feature::battery) || !has_battery() || ids.empty()) return;
    Item item;
    item.kind = Item::Kind::choice;
    item.id = L"battery.profile";
    item.label = tr("battery");
    item.detail = tr("battery_detail");
    item.icon = L'\uE83F';
    item.options = {tr("leave")};
    for (std::size_t i = 0; i < ids.size(); ++i) {
        item.options.push_back(profile_name(ids[i]));
        if (ids[i] == settings_.get_int("battery", "profile", 0)) item.selected = static_cast<int>(i) + 1;
    }
    item.changed = [this, ids](int chosen) {
        battery_wanted_ = false;
        if (battery_profile_) restore_held();
        store("battery", "profile", chosen > 0 && chosen <= static_cast<int>(ids.size()) ? std::to_string(ids[chosen - 1]) : "");
        battery_wanted_ = on_battery_;
        use_battery_profile();
    };
    items.push_back(item);
}

}  // namespace monilux
