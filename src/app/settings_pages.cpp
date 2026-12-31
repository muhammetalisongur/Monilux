// What the settings window shows and what its rows change.
#include "core/percent.h"
#include "app/controller.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <cwchar>
#include <utility>

#include "app/key_names.h"
#include "app/language.h"
#include "core/profiles.h"
#include "core/clock_schedule.h"
#include "platform/appearance.h"
#include "platform/links.h"
#include "platform/system.h"
#include "ui/identify.h"

namespace monilux {
namespace {

constexpr wchar_t kDefaultServer[] = L"photon.komoot.io";
constexpr std::size_t kShortestQuery = 2;

Item make(Item::Kind kind, const wchar_t* id, std::wstring label = {}) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

std::wstring degrees(const std::string& text) {
    if (text.empty()) return {};
    wchar_t buffer[32];
    swprintf_s(buffer, L"%.4f", std::strtod(text.c_str(), nullptr));
    return buffer;
}

}  // namespace

std::string monitor_section(const std::wstring& id) { return "monitor:" + narrow(id); }

void Controller::open_settings() {
    flyout_.close();
    // Asked anew each time: the monitor's own buttons may have changed something. Not while their
    // colours are ours.
    if (!settings_window_.handle() && warmed_.empty()) {
        details_requested_ = false;
        details_reads_ = 0;
    }
    settings_window_.open();
    if (has(Feature::volume) && !sound_watch_) {
        sound_watch_ = std::make_unique<SoundWatch>(window_, kSoundMessage);
        monitors_.read_sounds(kSoundsMessage);
    }
    refresh();
}

namespace {
enum PageId { kGeneral, kFeatures, kMonitors, kDay, kProfiles, kKeys, kAbout, kSupport };
}

// A page whose features are all off is not there.
void Controller::open_about() {
    open_settings();
    settings_window_.show_page(kAbout);
}

void Controller::open_off_method(const std::wstring& monitor) {
    open_.clear();
    open_.insert(L"monitor." + monitor);
    open_.insert(L"fold.monitor.more");
    settings_window_.show_row(kMonitors, L"off.mode." + monitor);
}

std::vector<SettingsPage> Controller::pages() const {
    std::vector<SettingsPage> pages{{kGeneral, L'\uE713', tr("page_general")},
                                    {kMonitors, L'\uE7F4', tr("page_monitors")}};
    if (has(Feature::schedule) || has(Feature::theme) || has(Feature::night_light) || (has(Feature::light_sensor) && feature_possible(Feature::light_sensor))) {
        pages.push_back({kDay, L'\uE706', tr("day_night")});
    }
    if (has(Feature::profiles)) pages.push_back({kProfiles, L'\uE734', tr("page_profiles")});
    pages.push_back({kKeys, L'\uE765', tr("page_keys")});
    pages.push_back({kFeatures, L'\uE71D', tr("page_features")});
    pages.push_back({kSupport, L'\uEB51', tr("page_support"), true});
    pages.push_back({kAbout, L'\uE946', tr("page_about"), true, newer_.empty() ? L"" : tr("update_badge")});
    return pages;
}

std::vector<Item> Controller::page_items(int page) {
    std::vector<Item> items;
    switch (page) {
    case kGeneral: general_page(items); break;
    case kFeatures: features_page(items); break;
    case kMonitors: monitors_page(items); break;
    case kDay: day_page(items); break;
    case kProfiles: profiles_page(items); break;
    case kKeys: keys_page(items); break;
    case kSupport: support_page(items); break;
    default: about_page(items); break;
    }
    return items;
}

void Controller::store(const std::string& section, const std::string& key, const std::string& value) {
    settings_.set(section, key, value);
    save_settings(settings_);
}

Item Controller::toggle(const wchar_t* id, const char* label, const char* section, const char* key, bool fallback,
                        std::function<void()> after) {
    Item item = make(Item::Kind::toggle, id, tr(label));
    item.on = settings_.get_int(section, key, fallback ? 1 : 0) != 0;
    item.toggled = [this, section = std::string(section), key = std::string(key), after](bool on) {
        store(section, key, on ? "1" : "0");
        if (after) after();
    };
    return item;
}

void Controller::apply_language() {
    load_language(settings_.get("general", "language"));
    flyout_.close();
    settings_window_.refresh();
}

void Controller::general_page(std::vector<Item>& items) {
    items.push_back(make(Item::Kind::heading, L"h.monilux", L"Monilux"));
    Item autostart = make(Item::Kind::toggle, L"autostart", tr("autostart"));
    autostart.on = autostart_enabled();
    autostart.toggled = [](bool on) { set_autostart(on); };
    autostart.icon = L'\uE7E8';
    items.push_back(autostart);
    Item language = make(Item::Kind::choice, L"language", tr("language"));
    language.options.push_back(tr("language_system"));
    const std::string chosen = settings_.get("general", "language");
    for (std::size_t i = 0; i < languages().size(); ++i) {
        language.options.push_back(languages()[i].name);
        if (languages()[i].tag == chosen) language.selected = static_cast<int>(i) + 1;
    }
    language.changed = [this](int index) {
        store("general", "language", index > 0 && index <= static_cast<int>(languages().size()) ? languages()[index - 1].tag : "");
        apply_language();
    };
    language.icon = L'\uE774';
    items.push_back(language);
    const auto style = parse_tray_style(settings_.get("tray", "style"));
    Item icon = make(Item::Kind::choice, L"tray.style", tr("look"));
    icon.options = {L"Monilux", tr("icon_rays"), tr("icon_sun"), tr("icon_monitor")};
    icon.selected = static_cast<int>(style);
    for (std::size_t i = 0; i < tray_pictures_.size(); ++i) {
        if (tray_pictures_[i]) DestroyIcon(tray_pictures_[i]);
        TrayLook look;
        look.style = static_cast<TrayStyle>(i);
        look.light_taskbar = apps_are_light();
        look.on_colour = i == static_cast<std::size_t>(style);
        tray_pictures_[i] = make_tray_icon(GetModuleHandleW(nullptr), look);
        icon.pictures.push_back(tray_pictures_[i]);
    }
    icon.changed = [this](int index) {
        store("tray", "style", std::string(to_string(static_cast<TrayStyle>(index))));
        update_icon();
    };
    Item moves = make(Item::Kind::toggle, L"tray.moves", tr("tray_moves"));
    moves.detail = tr(style == TrayStyle::monilux ? "tray_moves_knob" : style == TrayStyle::rays ? "tray_moves_rays" : style == TrayStyle::sun ? "tray_moves_sun" : "tray_moves_monitor");
    moves.on = tray_moves(settings_);
    moves.toggled = [this](bool on) {
        store("tray", "moves", on ? "1" : "0");
        update_icon();
    };
    if (section(items, L"fold.tray", tr("tray_icon"), icon.options[icon.selected] + (moves.on ? L"  \u00B7  " + tr("tray_moves") : L""), L'\uE706')) {
        const std::size_t from = items.size();
        items.push_back(icon);
        items.push_back(moves);
        join(items, from);
    }
    comfort_rows(items);
    items.push_back(make(Item::Kind::heading, L"h.settings", tr("settings")));
    transfer_rows(items);
}

void Controller::monitors_page(std::vector<Item>& items) {
    if (state_.monitors.empty()) {
        items.push_back(make(Item::Kind::note, L"none", tr("no_monitors")));
        return;
    }
    if (state_.monitors.size() == 1 && !std::exchange(single_opened_, true)) open_.insert(L"monitor." + state_.monitors[0].id);
    // A card for each monitor; what it can do opens under it.
    for (std::size_t i = 0; i < state_.monitors.size(); ++i) {
        const MonitorState& monitor = state_.monitors[i];
        std::wstring summary = tr("brightness") + L" " + percent_text(monitor.percent);
        if (const int shade = shade_of(monitor)) summary += L"  \u00B7  " + tr("dimming_short") + L" " + percent_text(shade);
        for (const MonitorDetails& details : details_) {
            if (details.id == monitor.id && details.input) summary += L"  \u00B7  " + input_label(monitor.id, static_cast<std::uint8_t>(*details.input));
        }
        if (!section(items, L"monitor." + monitor.id, monitor.label, summary, monitor.internal ? L'\uE7F8' : L'\uE7F4')) continue;
        const std::size_t from = items.size();
        monitor_rows(items, i);
        join(items, from);
    }
    if (state_.monitors.size() < 2) return;
    Item which = make(Item::Kind::action, L"identify", tr("identify"));
    which.anywhere = true;
    which.icon = L'\uE7B3';
    which.detail = tr("identify_detail");
    which.button = tr("show");
    which.quiet = true;
    which.clicked = [this] {
        std::map<std::wstring, std::wstring> names;
        for (const MonitorState& found : state_.monitors) names[found.id] = found.label;
        identify_monitors(names);
    };
    items.push_back(which);
    slider_rows(items);
    order_rows(items);
    match_rows(items);
    sound_rows(items);
    cleaning_rows(items);
}

void Controller::sync_sound_share() {
    const bool wanted = has(Feature::volume) && settings_.get_int("sound", "all", 0) != 0;
    if (!wanted) sound_share_.reset();
    else if (!sound_share_) sound_share_ = std::make_unique<SoundShare>();
}

bool Controller::can_share_sound() const {
    return std::count_if(details_.begin(), details_.end(), [](const MonitorDetails& found) { return !found.sound.empty(); }) > 1;
}

// The volume of Windows moves them all; each monitor's own volume balances them.
void Controller::sound_rows(std::vector<Item>& items) {
    if (!has(Feature::volume) || (!can_share_sound() && !sound_share_)) return;
    const auto source = std::find_if(details_.begin(), details_.end(), [](const MonitorDetails& found) { return found.sound_here; });
    const bool waits = sound_share_ && source == details_.end() && details_ready_;
    if (!section(items, L"fold.sound", tr("sound_all"), tr(waits && !open_.contains(L"fold.sound") ? "sound_all_wait" : "sound_all_detail"), L'\uE767')) return;
    const std::size_t from = items.size();
    Item all = toggle(L"sound.all", "sound_together", "sound", "all", false, [this] {
        sync_sound_share();
        read_details();  // where the sound goes now
        flyout_.update(rows(), linked());
    });
    if (waits) all.detail = tr("sound_all_wait");
    items.push_back(all);
    // Alone, a monitor has its volume on its own page.
    if (sound_share_ && source != details_.end()) {
        Item common = make(Item::Kind::slider, L"sound.windows", tr("sound_windows"));
        common.detail = tr("sound_windows_all");
        common.level = source->sound_volume;
        common.changed = [this, output = source->sound](int percent) {
            for (MonitorDetails& found : details_) {
                if (found.sound == output) found.sound_volume = percent;
            }
            monitors_.set_output_volume(output, percent);
        };
        items.push_back(common);
    }
    for (const MonitorState& monitor : state_.monitors) {
        if (!sound_share_ || source == details_.end()) break;
        const auto found = std::find_if(details_.begin(), details_.end(), [&](const MonitorDetails& details) { return details.id == monitor.id; });
        if (found == details_.end() || found->sound.empty()) continue;
        if (found->volume) {
            Item own = make(Item::Kind::slider, (L"sound.own." + monitor.id).c_str(), monitor.label);
            own.detail = tr("volume");
            own.level = *found->volume;
            own.changed = [this, id = monitor.id](int percent) {
                for (MonitorDetails& details : details_) {
                    if (details.id == id) details.volume = percent;
                }
                monitors_.set_feature(id, vcp::kVolume, percent);
                flyout_.update(rows(), linked());
            };
            items.push_back(own);
        }
        constexpr int kLow = 50;  // in Windows, on top of the common volume
        if (found->sound_here || found->sound_volume >= kLow) continue;
        Item low = make(Item::Kind::action, (L"sound.low." + monitor.id).c_str(), monitor.label + L": " + tr("sound_low"));
        low.detail = tr("sound_low_detail") + L" " + percent_text(found->sound_volume);
        low.button = tr("sound_low_button");
        low.clicked = [this, output = found->sound] {
            for (MonitorDetails& details : details_) {
                if (details.sound == output) details.sound_volume = 100;
            }
            monitors_.set_output_volume(output, 100);
            settings_window_.refresh();
        };
        items.push_back(low);
    }
    join(items, from);
}

// The order of the cards in the panel, changed here by dragging as well.
void Controller::order_rows(std::vector<Item>& items) {
    std::wstring names;
    for (const MonitorState& monitor : state_.monitors) names += (names.empty() ? L"" : L"  \u00B7  ") + monitor.label;
    if (!section(items, L"fold.order", tr("order"), names, L'\uE8CB')) return;
    const std::size_t from = items.size();
    for (std::size_t i = 0; i < state_.monitors.size(); ++i) {
        Item place = make(Item::Kind::place, (L"order." + state_.monitors[i].id).c_str(), state_.monitors[i].label);
        place.selected = static_cast<int>(i);
        place.changed = [this, i](int to) {
            std::vector<std::wstring> ids;
            for (const MonitorState& monitor : state_.monitors) ids.push_back(monitor.id);
            if (i >= ids.size() || to < 0 || to >= static_cast<int>(ids.size())) return;
            const std::wstring moved = ids[i];
            ids.erase(ids.begin() + i);
            ids.insert(ids.begin() + to, moved);
            order_cards(ids);
        };
        items.push_back(place);
    }
    items.push_back(make(Item::Kind::note, L"order.note", tr("order_detail")));
    Item panel = make(Item::Kind::toggle, L"order.panel", tr("order_panel"));
    panel.detail = tr("order_panel_detail");
    panel.on = has(Feature::panel_order);
    panel.toggled = [this](bool on) {
        set_feature_on(settings_, Feature::panel_order, on);
        save_settings(settings_);
        features_changed();
    };
    items.push_back(panel);
    join(items, from);
}

// Empty while the whole range of the monitor is used.
std::wstring range_text(const LevelRange& range) {
    if (range.low == 0 && range.high == 100) return {};
    return percent_text(range.low) + L" - " + percent_text(range.high);
}

void Controller::monitor_rows(std::vector<Item>& items, std::size_t index) {
    const MonitorState& monitor = state_.monitors[index];
    const std::wstring id = monitor.id;
    const std::string section_name = monitor_section(id);
    // Row ids carry the monitor, so editing and animation state never cross over.
    const auto row = [&](Item::Kind kind, const wchar_t* name, const char* label) {
        return make(kind, (name + (L"." + id)).c_str(), tr(label));
    };
    // The monitor may be gone when a row reports back: look it up again.
    const auto with_monitor = [this, id](auto&& change) {
        for (auto& found : state_.monitors) {
            if (found.id == id) change(found);
        }
    };

    Item name = row(Item::Kind::field, L"name", "name");
    name.value = widen(settings_.get(section_name, "name"));
    name.placeholder = monitor.default_label;
    name.submitted = [this, section_name, shown = name.value](const std::wstring& text) {
        if (text == shown) return;
        store(section_name, "name", narrow(text));
        apply_monitor_settings();
        flyout_.update(rows(), linked());
        settings_window_.refresh();
    };
    items.push_back(name);

    Item level = row(Item::Kind::slider, L"level", "brightness");
    level.level = monitor.percent;
    const LevelRange range = range_of(monitor);
    if (const std::wstring limits = range_text(range); !limits.empty()) {
        level.says = [range, limits](int percent) {
            std::wstring words = tr("level_real");
            if (const auto at = words.find(L"{n}"); at != std::wstring::npos) words.replace(at, 3, percent_text(to_hardware(percent, range)));
            return words + L"  \u00B7  " + tr("range_short") + L" " + limits;
        };
        level.detail = level.says(monitor.percent);
    }
    level.changed = [this, with_monitor](int percent) {
        with_monitor([&](MonitorState& found) {
            remember_levels();
            gate_.changed();
            found.percent = percent;
            write(found);
            update_icon();
            flyout_.update(rows(), linked());
        });
    };
    items.push_back(level);
    dimming_row(items, monitor);
    if (!monitor.internal && !monitor.software) detail_rows(items, monitor);
    // Closed, it says how things stand.
    std::wstring more = tr("connection_none");
    if (!monitor.software) more = monitor.internal ? L"" : tr("range") + L" " + percent_text(range.low) + L" - " + percent_text(range.high);
    if (can_power(monitor)) {
        more += (more.empty() ? L"" : L"  \u00B7  ") + tr("off_mode") + L": " + tr(settings_.get(section_name, "off") == "full" ? "off_full" : "off_sleep");
    }
    if (!section(items, L"fold.monitor.more", tr("monitor_more"), more)) return;

    Item shown = row(Item::Kind::toggle, L"shown", "show_in_panel");
    shown.on = !monitor.hidden;
    shown.toggled = [this, section_name](bool on) {
        store(section_name, "hidden", on ? "0" : "1");
        apply_monitor_settings();
        flyout_.update(rows(), linked());
    };
    items.push_back(shown);
    if (!monitor.internal && !monitor.software) {
        const auto limit = [&](const wchar_t* key, const char* label, const char* setting, int current) {
            Item item = row(Item::Kind::slider, key, label);
            item.level = current;
            item.changed = [this, section_name, setting = std::string(setting), with_monitor](int value) {
                store(section_name, setting, std::to_string(value));
                with_monitor([&](MonitorState& found) {
                    gate_.changed();
                    write(found);
                });
                flyout_.update(rows(), linked());
                settings_window_.refresh();  // the brightness above names the range
            };
            items.push_back(item);
        };
        limit(L"min", "lowest", "min", range.low);
        limit(L"max", "highest", "max", range.high);
        items.push_back(row(Item::Kind::note, L"range.note", "range_detail"));
    }
    if (can_power(monitor)) {
        Item power = row(Item::Kind::toggle, L"power", "power_lock");
        power.on = settings_.get_int(section_name, "power", 0) != 0;
        power.toggled = [this, section_name](bool on) { store(section_name, "power", on ? "1" : "0"); };
        items.push_back(power);
    }
    if (!monitor.internal && !monitor.software && has(Feature::power)) off_rows(items, monitor);
    for (const MonitorDetails& details : details_) {
        if (!has(Feature::input) || details.id != id || details.inputs.size() < 2) continue;
        std::wstring all;
        for (const std::uint8_t input : details.inputs) all += (all.empty() ? L"" : L"  \u00B7  ") + input_label(id, input);
        if (!section(items, L"fold.inputs." + id, tr("input_names"), all)) continue;
        for (const std::uint8_t input : details.inputs) {
            const std::string key = "input:" + std::to_string(input);
            Item own = row(Item::Kind::field, (L"input.name." + std::to_wstring(input)).c_str(), "input_names");
            own.label = default_input_label(id, input);
            own.value = widen(settings_.get(section_name, key));
            own.placeholder = own.label;
            own.submitted = [this, section_name, key, shown = own.value](const std::wstring& text) {
                if (text == shown) return;
                store(section_name, key, narrow(text));
                flyout_.update(rows(), linked());
                settings_window_.refresh();
            };
            items.push_back(own);
        }
    }
    factory_rows(items, monitor);
    if (!monitor.software) items.push_back(row(Item::Kind::note, L"connection", monitor.internal ? "connection_windows" : "connection_ddc"));
}

// Sleep is the safe way; fully off, some monitors no longer listen, so it can be tried first.
void Controller::off_rows(std::vector<Item>& items, const MonitorState& monitor) {
    const std::string section_name = monitor_section(monitor.id);
    if (!can_full_off(settings_.get(section_name, "powers"))) return;
    Item mode = make(Item::Kind::choice, (L"off.mode." + monitor.id).c_str(), tr("off_mode"));
    mode.options = {tr("off_sleep"), tr("off_full")};
    const bool full = settings_.get(section_name, "off") == "full";
    mode.selected = full ? 1 : 0;
    mode.stays = true;  // what it means and its test stand under it
    mode.changed = [this, section_name](int index) {
        if (!trying_) trial_monitor_.clear();  // said something about the other one
        store(section_name, "off", index ? "full" : "");
        apply_monitor_settings();
    };
    items.push_back(mode);
    Item meaning = make(Item::Kind::note, (L"off.note." + monitor.id).c_str(), tr(full ? "off_full_detail" : "off_sleep_detail"));
    meaning.under = mode.id;
    items.push_back(meaning);
    Item trial = make(Item::Kind::action, (L"off.try." + monitor.id).c_str(), tr(full ? "off_try" : "off_sleep_try"));
    trial.under = mode.id;
    trial.detail = tr(trial_monitor_ == monitor.id ? trial_status_.c_str() : "off_try_detail");
    trial.button = tr("try");
    trial.quiet = true;
    trial.enabled = !trying_;
    trial.clicked = [this, full, id = monitor.id] {
        if (std::exchange(trying_, true)) return;
        trial_monitor_ = id;
        trial_status_ = "off_trying";
        trial_full_ = full;
        monitors_.try_off(id, full, kTrialMessage);
    };
    items.push_back(trial);
}

bool Controller::can_power(const MonitorState& monitor) const {
    return has(Feature::power) && !monitor.internal && can_switch_off(settings_.get(monitor_section(monitor.id), "powers"));
}

void Controller::on_off_trial(OffTrial result) {
    trying_ = false;
    trial_status_ = result == OffTrial::stayed_on ? "off_ignored"
                  : result == OffTrial::woke      ? (trial_full_ ? "off_woke" : "off_sleep_woke")
                                                  : (trial_full_ ? "off_stuck" : "off_sleep_stuck");
    if (result == OffTrial::stuck && trial_full_) {  // it would stay dark after every unlock
        store(monitor_section(trial_monitor_), "off", "");
        apply_monitor_settings();
    }
    settings_window_.refresh();
}

// Contrast, volume and input: only what the monitor says it has.
void Controller::detail_rows(std::vector<Item>& items, const MonitorState& monitor) {
    const std::wstring id = monitor.id;
    const auto row = [&](Item::Kind kind, const wchar_t* name, const char* label) {
        return make(kind, (name + (L"." + id)).c_str(), tr(label));
    };

    MonitorDetails* details = nullptr;
    for (auto& found : details_) {
        if (found.id == id) details = &found;
    }
    if (!details_requested_) {
        details_requested_ = true;
        read_details();
    }
    if (!details) {
        if (details_.empty()) items.push_back(row(Item::Kind::note, L"reading", "refreshing"));
    } else {
        const auto slider = [&](const wchar_t* key, const char* label, std::uint8_t code, std::optional<int> MonitorDetails::*value) {
            if (!(details->*value)) return;
            Item item = row(Item::Kind::slider, key, label);
            item.level = *(details->*value);
            item.changed = [this, id, code, value](int percent) {
                for (auto& found : details_) {
                    if (found.id == id) found.*value = percent;
                }
                monitors_.set_feature(id, code, percent);
            };
            items.push_back(item);
        };
        if (has(Feature::contrast)) slider(L"contrast", "contrast", vcp::kContrast, &MonitorDetails::contrast);
        if (has(Feature::volume)) slider(L"volume", "volume", vcp::kVolume, &MonitorDetails::volume);
        if (has(Feature::volume) && details->muted) {
            Item mute = row(Item::Kind::toggle, L"mute", "mute");
            mute.on = *details->muted;
            mute.toggled = [this, id](bool on) {
                for (auto& found : details_) {
                    if (found.id == id) found.muted = on;
                }
                monitors_.set_raw(id, vcp::kMute, on ? 1 : 2);
            };
            items.push_back(mute);
        } else if (has(Feature::volume) && details->volume) {
            // It does not let the computer mute it: down to nothing, and back to what it was.
            Item mute = row(Item::Kind::toggle, L"mute", "mute");
            mute.on = *details->volume == 0;
            mute.toggled = [this, id](bool on) {
                for (auto& found : details_) {
                    if (found.id != id || !found.volume) continue;
                    if (on && *found.volume) store(monitor_section(id), "loud", std::to_string(*found.volume));
                    found.volume = on ? 0 : std::clamp(settings_.get_int(monitor_section(id), "loud", 50), 1, 100);
                    monitors_.set_feature(id, vcp::kVolume, *found.volume);
                }
                flyout_.update(rows(), linked());
            };
            items.push_back(mute);
        }
        if (has(Feature::volume) && !details->sound.empty()) {
            Item sound = row(Item::Kind::action, L"sound", "sound_here");
            sound.detail = tr("sound_here_detail");
            sound.button = tr(details->sound_here ? "sound_here_now" : "sound_here_button");
            sound.done = details->sound_here;
            if (!details->sound_here) {
                sound.clicked = [this, output = details->sound] {
                    monitors_.play_through(output);
                    for (MonitorDetails& found : details_) found.sound_here = found.sound == output;
                    settings_window_.refresh();
                    read_details();  // what became of it
                };
            }
            items.push_back(sound);
        }
        if (has(Feature::input) && !details->inputs.empty()) {
            Item input = row(Item::Kind::choice, L"input", "input");
            input.detail = tr("input_detail");
            for (std::size_t i = 0; i < details->inputs.size(); ++i) {
                input.options.push_back(input_label(id, details->inputs[i]));
                if (details->inputs[i] == details->input) input.selected = static_cast<int>(i);
            }
            input.changed = [this, id, inputs = details->inputs](int chosen) {
                if (chosen >= static_cast<int>(inputs.size())) return;
                for (auto& found : details_) {
                    if (found.id != id || found.input == inputs[chosen]) continue;
                    found.input = inputs[chosen];
                    switch_input(id, inputs[chosen]);
                }
            };
            items.push_back(input);
        }
    }

}

void Controller::location_rows(std::vector<Item>& items) {
    const auto at = position();
    const std::string method = settings_.get("location", "method", "search");

    // One line, opened to choose or change it, with what it is good for.
    std::wstring summary = tr("location_missing");
    if (at) {
        summary = widen(settings_.get("sun", "place"));
        if (summary.empty()) summary = degrees(settings_.get("sun", "latitude")) + L", " + degrees(settings_.get("sun", "longitude"));
        const auto place = schedule_place();
        for (const SunEvent event : {SunEvent::sunrise, SunEvent::sunset}) {
            const auto start = sun_event(event, std::time(nullptr), place->latitude, place->longitude);
            const int offset = event == SunEvent::sunrise ? place->offsets.sunrise : place->offsets.sunset;
            if (start) summary += L"  \u00B7  " + tr(event == SunEvent::sunrise ? "sunrise" : "sunset") + L" " + clock_of(*start + offset * 60);
        }
    }
    if (!section(items, L"fold.location", tr("location"), summary, L'\uE7B7')) return;
    const std::size_t from = items.size();
    Item selector = make(Item::Kind::segments, L"location.method");
    selector.options = {tr("method_windows"), tr("method_search"), tr("method_coordinates")};
    selector.selected = method == "windows" ? 0 : method == "coordinates" ? 2 : 1;
    selector.changed = [this](int index) {
        constexpr const char* names[] = {"windows", "search", "coordinates"};
        store("location", "method", names[index]);
        places_.clear();
        search_status_.clear();
    };
    items.push_back(selector);

    // The chosen place, however it was found, with a way to remove it.
    if (at) {
        const std::wstring place = widen(settings_.get("sun", "place"));
        Item chosen = make(Item::Kind::action, L"location.current", place.empty() ? tr("location") : place);
        chosen.detail = degrees(settings_.get("sun", "latitude")) + L", " + degrees(settings_.get("sun", "longitude"));
        chosen.button = tr("remove");
        chosen.quiet = chosen.removes = true;
        chosen.clicked = [this] { remove_location(); };
        items.push_back(chosen);
    }

    if (selector.selected == 0) {
        Item windows = make(Item::Kind::action, L"location.windows", tr("location"));
        windows.button = tr("use_windows");
        windows.clicked = [this] { request_location(); };
        items.push_back(windows);
    } else if (selector.selected == 1) {
        Item search = make(Item::Kind::field, L"location.search", tr("search"));
        search.value = search_text_;
        search.placeholder = tr("search_hint");
        for (const auto& found : places_) search.options.push_back(found.name);
        search.button = tr("search_button");
        search.selected = -1;
        search.submitted = [this](const std::wstring& query) { this->search(query); };
        search.changed = [this](int index) {
            if (index < static_cast<int>(places_.size())) choose_place(places_[index]);
        };
        items.push_back(search);
    } else {
        const auto coordinate = [&](const wchar_t* id, const char* label, const char* key, double limit) {
            Item field = make(Item::Kind::field, id, tr(label));
            field.field_kind = FieldKind::number;
            field.value = degrees(settings_.get("sun", key));
            field.submitted = [this, key = std::string(key), limit, shown = field.value](const std::wstring& text) {
                if (text == shown) return;
                wchar_t* end = nullptr;
                const double value = std::wcstod(text.c_str(), &end);
                if (!text.empty() && (*end != L'\0' || !std::isfinite(value) || std::abs(value) > limit)) {
                    search_status_ = "out_of_range";
                } else {
                    store("sun", key, text.empty() ? "" : narrow(text));
                    store("sun", "place", "");
                    search_status_.clear();
                    if (position()) follow_sun(settings_);
                    schedule_edited();
                }
                settings_window_.refresh();
            };
            items.push_back(field);
        };
        coordinate(L"location.latitude", "latitude", "latitude", 90);
        coordinate(L"location.longitude", "longitude", "longitude", 180);
    }
    if (search_status_ == "location_failed") {  // Windows asks only once, or never while its location is off
        Item open = make(Item::Kind::action, L"location.settings", tr("location_settings"));
        open.detail = tr("location_failed");
        open.button = tr("open_page");
        open.quiet = true;
        open.clicked = [] { open_link(L"ms-settings:privacy-location"); };
        items.push_back(open);
    } else if (!search_status_.empty()) items.push_back(make(Item::Kind::note, L"search.status", tr(search_status_.c_str())));
    join(items, from);
}

bool Controller::section(std::vector<Item>& items, const std::wstring& id, std::wstring label, std::wstring summary, wchar_t icon) {
    const bool open = open_.contains(id);
    Item header = make(Item::Kind::action, id.c_str(), std::move(label));
    header.detail = std::move(summary);
    header.fold = open ? 2 : 1;
    header.icon = icon;
    header.clicked = [this, id, icon] {
        if (open_.erase(id)) return;
        if (icon) open_.clear();
        open_.insert(id);
    };
    items.push_back(header);
    return open;
}

void Controller::join(std::vector<Item>& items, std::size_t from) {
    for (std::size_t i = from; i < items.size(); ++i) items[i].joined = true;
}

void Controller::choose_place(const Place& chosen) {
    const Place place = chosen;  // clearing the list below destroys the original
    settings_.set("sun", "latitude", std::to_string(place.latitude));
    settings_.set("sun", "longitude", std::to_string(place.longitude));
    settings_.set("sun", "place", narrow(place.name.substr(0, place.name.find(L','))));
    save_settings(settings_);
    places_.clear();
    search_text_.clear();
    search_status_.clear();
    follow_sun(settings_);
    schedule_edited();
}

// Without a location there is no sun: what followed it keeps the time it has today.
void Controller::remove_location() {
    if (const auto place = schedule_place()) {
        for (ScheduleEntry& entry : schedule_entries(settings_)) {
            if (!entry.event) continue;
            if (const auto minute = event_minute(*entry.event)) entry.minute = *minute;
            entry.event.reset();
            save_entry(settings_, entry);
        }
    }
    for (const char* key : {"latitude", "longitude", "place"}) settings_.set("sun", key, "");
    settings_.set("sun", "enabled", "0");
    save_settings(settings_);
    search_status_.clear();
    schedule_edited();
    update_icon();
}

// One request at a time, only when asked.
void Controller::search(const std::wstring& query) {
    if (search_busy_ || query.size() < kShortestQuery) return;
    search_busy_ = true;
    search_text_ = query;
    places_.clear();
    search_status_ = "searching";
    std::wstring server = widen(settings_.get("location", "search_server"));
    if (server.empty()) server = kDefaultServer;
    searching_ = std::jthread([window = window_, server, query, language = widen(current_language())] {
        auto result = std::make_unique<SearchResult>(search_places(server, query, language));
        if (PostMessageW(window, kSearchMessage, 0, reinterpret_cast<LPARAM>(result.get()))) result.release();
    });
    settings_window_.refresh();
}

void Controller::on_search(std::unique_ptr<SearchResult> result) {
    search_busy_ = false;
    places_ = std::move(result->places);
    search_status_ = !result->ok ? "search_failed" : places_.empty() ? "search_none" : "";
    settings_window_.refresh();
}

}  // namespace monilux
