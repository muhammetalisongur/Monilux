// The night light by the monitors' own colours: less blue and green, and back by day.
#include "app/controller.h"

#include <algorithm>

#include "app/language.h"
#include "platform/appearance.h"
#include "platform/links.h"
#include "platform/package.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr int kUsual = 48;  // as Windows starts with
constexpr UINT kPreviewMs = 3000;

}  // namespace

// A package cannot reach the night light of Windows; elsewhere the user chooses.
bool Controller::warm_by_monitors() const { return is_packaged() || settings_.get("night", "by") == "monitors"; }

bool Controller::night_possible() const {
    if (!is_packaged() || !details_ready_ || !details_have_colours_) return true;
    return std::any_of(details_.begin(), details_.end(), [](const MonitorDetails& found) { return found.gains.has_value(); });
}

int Controller::warmth() const { return std::clamp(settings_.get_int("night", "warmth", kUsual), 0, 100); }

std::optional<bool> Controller::night_on() const {
    if (warm_by_monitors()) return settings_.get_int("night", "warm", 0) != 0;
    return night_light();
}

bool Controller::switch_night(bool on) {
    if (!warm_by_monitors()) {
        const bool was = night_on().value_or(false);
        if (!set_night_light(on)) return false;
        const std::string lit = !on ? "" : was ? settings_.get("night", "lit") : "1";  // by us, not in Windows
        if (settings_.get("night", "lit") != lit) store("night", "lit", lit);
        return true;
    }
    if (night_on() != on) store("night", "warm", on ? "1" : "0");
    end_preview();
    sync_warmth();
    return true;
}

// The night light goes with the feature, unless it was turned on in Windows.
void Controller::release_night() {
    if (has(Feature::night_light)) return;
    const bool followed = settings_.get_int("night", "follow", 0) && settings_.get("night", "applied") == "night";
    const bool ours = warm_by_monitors() || followed || settings_.get_int("night", "lit", 0);
    if (ours && night_on().value_or(false)) switch_night(false);
    if (!settings_.get("night", "applied").empty()) store("night", "applied", "");  // turned on again it starts anew
}

void Controller::end_preview() {
    KillTimer(window_, kWarmthTimer);
    preview_warmth_ = false;
}

// Brings every monitor to what is wanted now. What a monitor had before is kept in the settings
// until it has taken it back, so that nothing stays warm after a crash or with the cable out.
void Controller::sync_warmth() {
    const bool warm = warm_by_monitors() && has(Feature::night_light) && (night_on().value_or(false) || preview_warmth_);
    const bool kept = std::any_of(state_.monitors.begin(), state_.monitors.end(), [this](const MonitorState& monitor) {
        return !settings_.get(monitor_section(monitor.id), "gains").empty();
    });
    if (!warm && !kept) return;
    if (!details_ready_ || !details_have_colours_) return load_colours();  // comes back here with the answer
    struct Write {
        std::wstring id;
        Gains gains;
        bool back;
    };
    std::vector<Write> writes;
    bool learned = false;
    for (MonitorDetails& found : details_) {
        if (!found.gains) continue;
        // Some monitors wake up on any command: a switched off one waits.
        if (std::find(profile_off_.begin(), profile_off_.end(), found.id) != profile_off_.end()) continue;
        const std::string section = monitor_section(found.id);
        auto own = parse_gains(settings_.get(section, "gains"));
        const auto written = warmed_.find(found.id);
        if (warm) {
            if (!own) {
                own = found.gains;
                settings_.set(section, "gains", gains_text(*own));
                learned = true;
            }
            if (written != warmed_.end() && written->second == warmth()) continue;
            warmed_[found.id] = warmth();
            writes.push_back({found.id, warm_gains(*own, warmth()), false});
        } else if (own) {
            const bool ours = written != warmed_.end() || still_warm(*found.gains, *own, warmth());
            if (written != warmed_.end()) warmed_.erase(written);
            if (ours) {
                writes.push_back({found.id, *own, true});
                found.gains = own;
            } else {
                settings_.set(section, "gains", "");
                learned = true;
            }
        }
    }
    if (learned) save_settings(settings_);  // before anything changes
    for (const Write& write : writes) monitors_.set_gains(write.id, write.gains, write.back, kColoursMessage);
}

void Controller::load_colours() {
    if (colours_asked_) return;
    colours_asked_ = details_requested_ = true;
    read_details();
}

void Controller::read_details() { monitors_.read_details(kDetailsMessage, colours_asked_ || warm_by_monitors()); }

void Controller::on_colours(const std::wstring& id, MonitorService::Colours outcome) {
    if (outcome == MonitorService::Colours::refused) {
        // Not offered again until the monitors are read anew; the page names it.
        for (MonitorDetails& found : details_) {
            if (found.id == id) found.gains.reset();
        }
        warmed_.erase(id);
        // Part of it may have arrived all the same.
        if (const auto own = parse_gains(settings_.get(monitor_section(id), "gains"))) monitors_.set_gains(id, *own, true, kColoursMessage);
        settings_window_.refresh();
        return;
    }
    if (warmed_.contains(id)) return;  // warm again meanwhile
    if (outcome == MonitorService::Colours::lost) {
        // What it had stays kept; it is read again and tried once more, at the latest at the next start.
        if (details_reads_ < kMostReads) load_colours();
        return;
    }
    // It has its own colours: there is nothing left to keep.
    settings_.set(monitor_section(id), "gains", "");
    save_settings(settings_);
}

// Before the program ends or its settings are replaced.
void Controller::give_colours_back() {
    end_preview();
    for (MonitorDetails& found : details_) {
        if (!warmed_.contains(found.id)) continue;
        const auto own = parse_gains(settings_.get(monitor_section(found.id), "gains"));
        if (!own) continue;
        found.gains = own;
        monitors_.set_gains(found.id, *own, true, 0);
    }
    warmed_.clear();
}

void Controller::choose_night_source(bool monitors) {
    if (monitors == warm_by_monitors()) return;
    const bool on = night_on().value_or(false);
    if (on) switch_night(false);
    store("night", "by", monitors ? "monitors" : "");
    if (on) switch_night(true);
    appearance_again();
}

void Controller::warmth_rows(std::vector<Item>& items, bool joined, bool on) {
    const bool monitors = warm_by_monitors(), possible = night_possible();
    if (!is_packaged() && on) {
        Item by;
        by.kind = Item::Kind::choice;
        by.id = L"night.by";
        by.label = tr("night_by");
        by.detail = monitors ? tr("night_by_detail") : L"";
        by.joined = joined;
        by.options = {L"Windows", tr("night_by_monitors")};
        by.selected = monitors ? 1 : 0;
        by.changed = [this](int index) { choose_night_source(index == 1); };
        items.push_back(by);
        joined = true;
    }
    const auto strength = monitors ? std::optional(warmth()) : night_light_strength();
    if (strength && possible && on) {
        Item slider;
        slider.kind = Item::Kind::slider;
        slider.id = L"night.strength";
        slider.label = tr("night_strength");
        slider.joined = joined;
        slider.level = *strength;
        slider.changed = [this, monitors](int percent) {
            if (!monitors) {
                set_night_light_strength(percent);
                return;
            }
            store("night", "warmth", std::to_string(percent));
            if (!night_on().value_or(false)) {  // shown for a moment by day too
                preview_warmth_ = true;
                SetTimer(window_, kWarmthTimer, kPreviewMs, nullptr);
            }
            sync_warmth();
        };
        items.push_back(slider);
    }
    if (monitors && possible && on) {
        if (!details_ready_ || !details_have_colours_) load_colours();
        std::wstring missing;
        for (const MonitorState& monitor : state_.monitors) {
            const bool can = std::any_of(details_.begin(), details_.end(), [&](const auto& found) { return found.id == monitor.id && found.gains; });
            if (!can) missing += (missing.empty() ? L"" : L", ") + monitor.label;
        }
        Item note;
        note.id = L"night.missing";
        note.joined = true;
        if (!details_ready_ || !details_have_colours_) note.label = tr("refreshing");
        else if (!missing.empty()) note.label = tr("night_missing") + L" " + missing;
        if (!note.label.empty()) items.push_back(note);
    }
    // Where the program can do all of it by itself, there is nothing to look for in Windows.
    if (!is_packaged() && night_on()) return;
    Item page;
    page.kind = Item::Kind::action;
    page.id = L"night.windows";
    page.label = tr("night_windows");
    page.detail = tr("night_windows_detail");
    page.button = tr("open_page");
    page.quiet = true;
    page.joined = joined && possible;
    if (!page.joined) page.icon = L'\uE708';
    page.clicked = [] { open_link(L"ms-settings:nightlight"); };
    items.push_back(page);
}

}  // namespace monilux
