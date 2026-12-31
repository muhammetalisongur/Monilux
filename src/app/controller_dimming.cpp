// Darker than a monitor can go by itself: a layer over its picture. It also stands in for the
// brightness of monitors that do not take it from the computer.
#include "core/percent.h"
#include "app/controller.h"

#include <algorithm>

#include "app/language.h"
#include "platform/system.h"

namespace monilux {

int Controller::shade_of(const MonitorState& monitor) const {
    const auto found = shades_.find(monitor.id);
    return found == shades_.end() || monitor.percent > 0 || monitor.software ? 0 : found->second;
}

void Controller::sync_shades() {
    std::map<std::wstring, int> layers;
    for (const MonitorState& monitor : state_.monitors) {
        if (monitor.software) {
            software_levels_[monitor.id] = monitor.percent;
            layers[monitor.id] = kDarkestShade - monitor.percent;
            continue;
        }
        if (monitor.percent > 0) shades_.erase(monitor.id);  // brighter again, by whatever way
        layers[monitor.id] = shade_of(monitor);
    }
    if (blank_) {
        for (const MonitorState& monitor : state_.monitors) layers[monitor.id] = Shades::kBlack;
    }
    layers_.set(layers);
}

void Controller::set_shade(const std::wstring& id, int shade) {
    const bool was_active = active_profile_ != 0;
    changed_by_hand({id});
    cancel_ramp();
    gate_.changed();
    for (MonitorState& monitor : state_.monitors) {
        if (monitor.id != id || monitor.software) continue;
        const bool dark = monitor.percent == 0;
        if (shade > 0) shades_[id] = shade;
        else shades_.erase(id);
        if (shade > 0 && !dark) {
            monitor.percent = 0;
            write(monitor);
            update_icon();
        }
        sync_shades();
        if (!dark || was_active) flyout_.update(rows(), linked());
    }
    update_tip();
    settings_window_.refresh();
}

void Controller::step_monitor(MonitorState& monitor, int change) {
    set_level(monitor, on_scale({monitor.percent, shade_of(monitor)}) + change);
}

void Controller::set_level(MonitorState& monitor, int at) {
    const Level to = from_scale(has(Feature::dimming) && !monitor.software ? at : std::max(at, 0));
    monitor.percent = to.percent;
    if (to.shade > 0) shades_[monitor.id] = to.shade;
    else shades_.erase(monitor.id);
    write(monitor);
}

std::wstring Controller::level_text(int percent, int shade) const {
    std::wstring text = percent_text(percent);
    if (percent == 0 && shade > 0 && has(Feature::dimming)) text += L" + " + tr("dimming_short") + L" " + percent_text(shade);
    return text;
}

// A monitor that has ever answered over DDC/CI is only asleep or switched off now: it is not
// darkened in its place.
void Controller::take_software_monitors() {
    bool learned = false;
    std::erase_if(state_.monitors, [&](MonitorState& monitor) {
        if (monitor.internal) return false;
        const std::string section = monitor_section(monitor.id);
        const bool answered = settings_.get_int(section, "ddc", 0) != 0;
        if (!monitor.software) {
            if (!answered) settings_.set(section, "ddc", "1");
            learned = learned || !answered;
            return false;
        }
        if (answered || !has(Feature::dimming)) return true;
        const auto known = software_levels_.find(monitor.id);
        monitor.percent = known == software_levels_.end() ? 100 : known->second;
        return false;
    });
    if (learned) save_settings(settings_);
}

void Controller::dimming_row(std::vector<Item>& items, const MonitorState& monitor) {
    if (!has(Feature::dimming) || monitor.software) return;
    Item item;
    item.kind = Item::Kind::slider;
    item.id = L"dimming." + monitor.id;
    item.label = tr("dimming");
    item.detail = tr("dimming_detail");
    item.level = shade_of(monitor);
    item.changed = [this, id = monitor.id](int shade) {
        set_shade(id, shade);
        flyout_.update(rows(), linked());
    };
    items.push_back(item);
}

}  // namespace monilux
