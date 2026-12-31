// The same percent, equally bright to the eye: the user sets the monitors to look alike once.
#include "app/controller.h"

#include <algorithm>

#include "app/language.h"
#include "core/event_log.h"
#include "platform/system.h"

namespace monilux {
namespace {

// Windows and darkened pictures have no scale of their own that could be bent.
bool matchable(const MonitorState& monitor) { return !monitor.internal && !monitor.software; }

}  // namespace

bool Controller::can_match() const {
    const auto own = std::count_if(state_.monitors.begin(), state_.monitors.end(), matchable);
    const bool panel = std::any_of(state_.monitors.begin(), state_.monitors.end(), [](const auto& monitor) { return monitor.internal; });
    return has(Feature::match) && own + (panel ? 1 : 0) > 1;
}

bool Controller::matched() const {
    return std::any_of(state_.monitors.begin(), state_.monitors.end(), [this](const auto& monitor) { return range_of(monitor).at > 0; });
}

// What they show now is one and the same percent from here on; nothing on the screens changes.
void Controller::match_monitors() {
    std::vector<int> levels;
    std::optional<int> panel;
    for (const MonitorState& monitor : state_.monitors) {
        if (monitor.internal) panel = monitor.percent;
        if (matchable(monitor)) levels.push_back(to_hardware(monitor.percent, range_of(monitor)));
    }
    int sum = 0;
    std::size_t next = 0;
    for (const MonitorState& monitor : state_.monitors) {
        if (matchable(monitor)) sum += from_hardware(levels[next++], limits_of(monitor));
    }
    if (levels.empty()) return;
    const int count = static_cast<int>(levels.size());
    const int common = panel.value_or((sum + count / 2) / count);
    next = 0;
    bool possible = true;
    for (const MonitorState& monitor : state_.monitors) {
        if (matchable(monitor)) possible = with_match(limits_of(monitor), common, levels[next++]).at > 0 && shade_of(monitor) == 0 && possible;
    }
    match_failed_ = !possible;
    if (!possible) return;
    before_hand_.clear();  // these percents mean something else from here on
    gate_.changed();
    next = 0;
    for (MonitorState& monitor : state_.monitors) {
        if (!matchable(monitor)) continue;
        const std::string section = monitor_section(monitor.id);
        settings_.set(section, "match_at", std::to_string(common));
        settings_.set(section, "match_level", std::to_string(levels[next++]));
        monitor.percent = common;
    }
    save_settings(settings_);
    log_event("monitors matched at " + std::to_string(common) + " %");
    update_icon();
    flyout_.update(rows(), linked());
}

void Controller::unmatch_monitors() {
    before_hand_.clear();
    gate_.changed();
    for (MonitorState& monitor : state_.monitors) {
        const int level = to_hardware(monitor.percent, range_of(monitor));
        settings_.set(monitor_section(monitor.id), "match_at", "");
        settings_.set(monitor_section(monitor.id), "match_level", "");
        if (matchable(monitor)) monitor.percent = from_hardware(level, range_of(monitor));
    }
    save_settings(settings_);
    update_icon();
    flyout_.update(rows(), linked());
}

void Controller::match_rows(std::vector<Item>& items) {
    if (!can_match()) return;
    if (!section(items, L"fold.match", tr("match"), tr(matched() ? "match_on" : "match_detail"), L'\uE793')) {
        match_failed_ = false;
        return;
    }
    const std::size_t from = items.size();
    const auto add = [&](Item::Kind kind, std::wstring id, std::wstring label) -> Item& {
        Item item;
        item.kind = kind;
        item.id = std::move(id);
        item.label = std::move(label);
        items.push_back(std::move(item));
        return items.back();
    };
    if (focus_) {  // the levels are not the user's own now
        add(Item::Kind::note, L"match.focus", tr("focus_mode") + L": " + tr("turn_off"));
        join(items, from);
        return;
    }
    add(Item::Kind::note, L"match.how", tr("match_how"));
    for (const MonitorState& monitor : state_.monitors) {
        if (monitor.software) continue;
        Item& level = add(Item::Kind::slider, L"match.level." + monitor.id, monitor.label);
        level.level = monitor.percent;
        level.changed = [this, id = monitor.id](int percent) {
            for (MonitorState& found : state_.monitors) {
                if (found.id != id) continue;
                remember_levels();
                gate_.changed();
                found.percent = percent;
                write(found);
            }
            update_icon();
            flyout_.update(rows(), linked());
        };
    }
    Item& done = add(Item::Kind::action, L"match.done", tr("match_done"));
    done.button = tr("match_button");
    done.clicked = [this] { match_monitors(); };
    if (match_failed_) add(Item::Kind::note, L"match.failed", tr("match_failed"));
    if (matched()) {
        Item& undo = add(Item::Kind::action, L"match.undo", tr("match_undo"));
        undo.button = tr("remove");
        undo.quiet = undo.removes = true;
        undo.clicked = [this] { unmatch_monitors(); };
    }
    join(items, from);
}

}  // namespace monilux
