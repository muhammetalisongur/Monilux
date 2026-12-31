// Presentation mode: bright screens that stay on, and nothing that gets in the way. And the black
// screens for cleaning them.
#include "app/controller.h"

#include <algorithm>
#include <utility>

#include "app/language.h"
#include "core/event_log.h"
#include "platform/cleaning.h"

namespace monilux {

int Controller::present_level() const { return std::clamp(settings_.get_int("present", "level", 80), 1, 100); }

// Raises what is darker; a screen that is brighter already stays as it is.
void Controller::set_presenting(bool on) {
    if (on == presenting_ || (on && (locked_ || !has(Feature::present)))) return;
    log_event(on ? "presentation started" : "presentation ended");
    if (on) {
        end_idle();
        focus_after_present_ = focus_;
        if (focus_) set_focus_mode(false);
        if (held_) restore_held();
        presenting_ = true;
        present_levels_.clear();
        for (const MonitorState& monitor : state_.monitors) {
            const int now = on_scale({monitor.percent, shade_of(monitor)});
            present_levels_.push_back({monitor.id, now, now, now});
        }
        apply_present_level();
        if (settings_.get_int("present", "notify", 1) && !flyout_.is_open()) {  // its button in the panel says so itself
            update_notice_ = theme_notice_ = false;
            tray_.notify(tr("present_text"));
        }
    } else {
        presenting_ = false;
        cancel_ramp();
        gate_.changed();
        for (const Slow& kept : std::exchange(present_levels_, {})) {
            for (MonitorState& monitor : state_.monitors) {
                // Changed by hand meanwhile: that is what is wanted.
                if (monitor.id == kept.id && on_scale({monitor.percent, shade_of(monitor)}) == kept.last) set_level(monitor, kept.from);
            }
        }
        move_panel(linked_level());
        if (std::exchange(focus_after_present_, false)) set_focus_mode(true);
        arm_break();
    }
    update_awake();
    update_icon();
    flyout_.update(rows(), linked());
    settings_window_.refresh();
    if (!on) {
        run_schedule();  // what fell due meanwhile
        use_battery_profile();
        watch_attached();
    }
}

void Controller::apply_present_level() {
    cancel_ramp();
    gate_.changed();
    for (Slow& kept : present_levels_) {
        for (MonitorState& monitor : state_.monitors) {
            if (monitor.id != kept.id || on_scale({monitor.percent, shade_of(monitor)}) != kept.last) continue;
            const int wanted = std::max(kept.from, present_level());
            if (wanted != kept.last) set_level(monitor, wanted);
            kept.last = on_scale({monitor.percent, shade_of(monitor)});
        }
    }
    move_panel(linked_level());
}

void Controller::clean_screens() {
    if (locked_ || !has(Feature::cleaning)) return;
    const int seconds = std::clamp(settings_.get_int("cleaning", "seconds", 30), 10, 300);
    flyout_.close();
    if (start_cleaning(seconds, {tr("cleaning_locked"), tr("cleaning_finish"), rtl_language()}, window_, kCleanedMessage)) log_event("screens black for cleaning");
}

void Controller::cleaning_rows(std::vector<Item>& items) {
    if (!has(Feature::cleaning)) return;
    constexpr int kSeconds[] = {30, 60, 120};
    Item length;
    length.id = L"cleaning.seconds";
    length.kind = Item::Kind::choice;
    length.label = tr("cleaning_length");
    length.options = {L"30 " + tr("seconds_short"), duration_text(1), duration_text(2)};
    const int now = settings_.get_int("cleaning", "seconds", 30);
    for (int i = 0; i < 3; ++i) {
        if (now >= kSeconds[i]) length.selected = i;
    }
    length.changed = [this, kSeconds](int chosen) { store("cleaning", "seconds", std::to_string(kSeconds[std::clamp(chosen, 0, 2)])); };
    if (!section(items, L"fold.cleaning", tr("cleaning"), tr("cleaning_detail"), L'\uE75C')) return;
    const std::size_t from = items.size();
    items.push_back(length);
    Item start;
    start.id = L"cleaning.start";
    start.kind = Item::Kind::action;
    start.label = tr("cleaning_begin");
    start.button = tr("cleaning_start");
    start.clicked = [this] { clean_screens(); };
    items.push_back(start);
    join(items, from);
}

void Controller::present_rows(std::vector<Item>& items) {
    if (!has(Feature::present)) return;
    Item mode;
    mode.id = L"present.on";
    mode.kind = Item::Kind::toggle;
    mode.icon = L'\uE786';
    mode.label = tr("present");
    mode.detail = tr("present_detail");
    mode.on = presenting_;
    mode.toggled = [this](bool on) { set_presenting(on); };
    items.push_back(mode);
    if (!mode.on) return;
    Item level;
    level.id = L"present.level";
    level.kind = Item::Kind::slider;
    level.joined = true;
    level.label = tr("present_level");
    level.level = present_level();
    level.changed = [this](int value) {
        store("present", "level", std::to_string(std::max(value, 1)));
        apply_present_level();
        update_icon();
        flyout_.update(rows(), linked());
    };
    items.push_back(level);
    Item notice = toggle(L"present.notify", "present_notify", "present", "notify", true);
    notice.joined = true;
    items.push_back(notice);
}

}  // namespace monilux
