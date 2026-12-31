// Profiles: named sets of levels, night light and theme, and their page.
#include "core/percent.h"
#include "app/controller.h"

#include <algorithm>
#include <ctime>

#include "app/key_names.h"
#include "app/language.h"
#include "core/event_log.h"
#include "core/profiles.h"
#include "core/vcp.h"
#include "platform/cleaning.h"
#include "platform/appearance.h"
#include "platform/displays.h"
#include "platform/light_sensor.h"
#include "platform/programs.h"
#include "platform/system.h"

namespace monilux {
namespace {

Item make(Item::Kind kind, const std::wstring& id, std::wstring label = {}) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

}  // namespace

std::wstring Controller::input_label(const std::wstring& monitor, std::uint8_t input) const {
    const std::wstring own = widen(settings_.get(monitor_section(monitor), "input:" + std::to_string(input)));
    return own.empty() ? default_input_label(monitor, input) : own;
}

// A monitor goes back by itself when nothing is connected to the input, so for a while it is asked
// what it shows.
void Controller::switch_input(const std::wstring& monitor, int input) {
    monitors_.set_raw(monitor, vcp::kInput, static_cast<std::uint32_t>(input));
    input_moved_.insert(monitor);
    input_checks_ = 0;
    SetTimer(window_, kInputTimer, 4000, nullptr);
}

void Controller::check_inputs() {
    for (const std::wstring& id : input_moved_) monitors_.read_input(id, kInputMessage);
    if (++input_checks_ < 8) return;
    KillTimer(window_, kInputTimer);
    input_moved_.clear();
}

std::wstring Controller::default_input_label(const std::wstring& monitor, std::uint8_t input) const {
    if (has_input_name(input)) {
        for (const MonitorDetails& found : details_) {
            if (found.id == monitor) return input_name(input, found.inputs);
        }
        return input_name(input);
    }
    return tr("input_other") + L" (" + input_name(input) + L")";  // a code of its maker
}

std::vector<std::uint8_t> Controller::panel_inputs(const MonitorDetails& details) const {
    std::vector<std::uint8_t> own;
    for (const std::uint8_t input : details.inputs) {
        if (!settings_.get(monitor_section(details.id), "input:" + std::to_string(input)).empty()) own.push_back(input);
    }
    return named_inputs(details.inputs, own);
}

std::wstring Controller::profile_name(int id) const {
    const std::wstring own = widen(settings_.get(profile_section(id), "name"));
    if (!own.empty()) return own;
    constexpr const char* standard[] = {"profile_work", "profile_film", "profile_game"};
    return id <= 3 ? tr(standard[id - 1]) : tr("profile") + L" " + std::to_wstring(profile_number(settings_, id));
}

bool Controller::profile_saved(int id) const { return profile_has_content(settings_, id); }

std::vector<int> Controller::saved_profiles() const {
    if (!has(Feature::profiles)) return {};
    std::vector<int> ids = profile_ids(settings_);
    std::erase_if(ids, [this](int id) { return !profile_saved(id); });
    return ids;
}

int Controller::resting_level(const MonitorState& monitor) const {
    for (const auto* kept : {&before_focus_, &before_idle_}) {
        for (const auto& [id, percent] : *kept) {
            if (id == monitor.id) return percent;
        }
    }
    return monitor.percent;
}

// What one monitor shows now, as a profile would keep it.
ProfileMonitor Controller::current_values(const MonitorState& monitor) const {
    ProfileMonitor values;
    values.level = resting_level(monitor);
    if (const int shade = shade_of(monitor); values.level == 0 && shade > 0) values.shade = shade;
    for (const MonitorDetails& details : details_) {
        if (details.id != monitor.id) continue;
        values.contrast = details.contrast;
        values.volume = details.volume;
        values.input = details.input;
    }
    return values;
}

void Controller::capture_profile(int id) {
    for (const MonitorState& monitor : state_.monitors) {
        ProfileMonitor values = current_values(monitor);
        // Saving must not move a monitor to another computer later.
        values.input = profile_monitor(settings_, id, narrow(monitor.id)).input;
        if (std::find(profile_off_.begin(), profile_off_.end(), monitor.id) != profile_off_.end()) {
            values = {};
            values.off = true;
        }
        set_profile_monitor(settings_, id, narrow(monitor.id), values);
    }
    const std::string section = profile_section(id);
    if (const auto night = night_on(); night && has(Feature::night_light)) settings_.set(section, "night", *night ? "on" : "off");
    if (has(Feature::theme)) settings_.set(section, "theme", light_theme() ? "light" : "dark");
    save_settings(settings_);
}

// Written even when it seems unchanged: the monitor's own buttons may have moved it.
void Controller::set_values(MonitorState& monitor, const ProfileMonitor& values) {
    if (values.level) {
        set_level(monitor, on_scale({*values.level, values.shade.value_or(0)}));
    }
    if (monitor.internal || monitor.software) return;
    MonitorDetails* details = nullptr;
    for (MonitorDetails& found : details_) {
        if (found.id == monitor.id) details = &found;
    }
    const bool contrast = values.contrast && has(Feature::contrast), volume = values.volume && has(Feature::volume);
    const bool input = values.input && has(Feature::input);
    if (contrast) monitors_.set_feature(monitor.id, vcp::kContrast, *values.contrast);
    if (volume) monitors_.set_feature(monitor.id, vcp::kVolume, *values.volume);
    if (input) switch_input(monitor.id, *values.input);
    if (!details) return;
    if (contrast) details->contrast = values.contrast;
    if (volume) details->volume = values.volume;
    if (input) details->input = values.input;
}

void Controller::choose_profile(int id) {
    battery_wanted_ = false;  // a choice by hand outlasts the battery
    if (can_go_back(id)) {
        if (held_) restore_held();
        else give_back(Held(*before_profile_));
    } else if (id != pending_profile_) {  // one on its way is not asked for again
        apply_profile(id);
    }
}

bool Controller::can_go_back(int id) const {
    return id == active_profile_ && (held_ || before_profile_);
}

void Controller::apply_profile(int id) { apply_profile(id, settings_.get_int(profile_section(id), "minutes", 0) > 0); }

// Every profile has to know what to give back. For a temporary one the monitors are read again
// first; for the others what is known is enough, so that they come at once.
void Controller::apply_profile(int id, bool hold) {
    if (!has(Feature::profiles) || locked_ || !profile_saved(id)) return;
    cancel_pending();
    if (!hold && details_ready_) {
        apply_now(id, false);
        return;
    }
    pending_profile_ = id;
    pending_hold_ = hold;
    details_requested_ = true;
    refresh();
    read_details();  // answered after the refresh
}

void Controller::cancel_pending() { pending_profile_ = 0; }

// Applied once: the schedule takes over again at its next change.
void Controller::apply_now(int id, bool hold) {
    if (locked_ || !profile_saved(id)) return;
    log_event("profile " + std::to_string(id) + (hold ? ", for a while" : ""));
    end_idle();
    const std::string section = profile_section(id);
    if (!hold) {
        remember_levels();
        forget_held();
        battery_profile_ = 0;
    } else if (app_profile_ != id) {  // chosen by hand: the program no longer decides
        app_profile_ = 0;
        app_screens_.clear();
        watch_exit(nullptr, window_, kForegroundMessage);
    }
    // What it wants of a monitor: nothing where the program is not.
    const bool here_only = !app_screens_.empty();
    const auto wanted_of = [&](const std::wstring& monitor) {
        const bool elsewhere = here_only && std::find(app_screens_.begin(), app_screens_.end(), monitor) == app_screens_.end();
        return elsewhere ? ProfileMonitor{} : profile_monitor(settings_, id, narrow(monitor));
    };
    cancel_ramp();
    gate_.changed();

    std::vector<std::wstring> connected, wanted_off;
    std::vector<bool> off;
    for (const MonitorState& monitor : state_.monitors) {
        connected.push_back(monitor.id);
        off.push_back(has(Feature::power) && !monitor.internal && wanted_of(monitor.id).off);
    }
    off = keep_one_on(std::move(off));
    for (std::size_t i = 0; i < off.size(); ++i) {
        if (off[i]) wanted_off.push_back(connected[i]);
    }
    for (const std::wstring& monitor : profile_off_) {  // off and no longer listed by Windows
        if (std::find(connected.begin(), connected.end(), monitor) == connected.end() &&
            wanted_of(monitor).off) {
            wanted_off.push_back(monitor);
        }
    }

    const std::string night = has(Feature::night_light) ? settings_.get(section, "night") : "";
    const std::string theme = has(Feature::theme) ? settings_.get(section, "theme") : "";
    const auto keep = [&](Held& kept_values) {
        for (const MonitorState& monitor : state_.monitors) {
            const ProfileMonitor back = values_to_return(wanted_of(monitor.id), current_values(monitor));
            if (!back.touches()) continue;
            const auto kept = std::find_if(kept_values.monitors.begin(), kept_values.monitors.end(),
                                           [&](const auto& entry) { return entry.first == monitor.id; });
            if (kept == kept_values.monitors.end()) kept_values.monitors.emplace_back(monitor.id, back);
            else keep_first(kept->second, back);
        }
        if (!night.empty() && !kept_values.night) kept_values.night = night_on();
        if (!theme.empty() && !kept_values.light) kept_values.light = light_theme();
    };
    if (hold) {
        if (!held_) {
            held_.emplace();
            held_->here_only = here_only;
            held_->off = profile_off_;
        }
        held_->here_only = held_->here_only && here_only;
        keep(*held_);
    } else if (id != active_profile_) {  // applied once more it still goes back to the same
        before_profile_.emplace();
        before_profile_->off = profile_off_;
        keep(*before_profile_);
    }

    const PowerPlan plan = power_plan(connected, wanted_off, profile_off_);
    profile_off_ = plan.off_after;
    if (!plan.wake.empty()) monitors_.set_profile_power(plan.wake, {});

    bool levels = false;
    for (MonitorState& monitor : state_.monitors) {
        if (std::find(wanted_off.begin(), wanted_off.end(), monitor.id) != wanted_off.end()) continue;
        const ProfileMonitor wanted = wanted_of(monitor.id);
        if (wanted.level) {
            levels = !here_only;
            std::erase_if(before_focus_, [&](const auto& entry) { return entry.first == monitor.id; });
        }
        set_values(monitor, wanted);
    }
    if (!plan.sleep.empty()) monitors_.set_profile_power({}, plan.sleep);
    if (levels) move_panel(linked_level());
    if (focus_) focus_on(focused_);  // dims the others again, over the new levels
    if (night == "on" || night == "off") switch_night(night == "on");
    else sync_warmth();  // those it woke up
    if (theme == "light" || theme == "dark") show_theme(theme == "light");

    active_profile_ = id;
    KillTimer(window_, kProfileTimer);
    const int minutes = std::clamp(settings_.get_int(section, "minutes", 0), 0, 24 * 60);
    if (hold && minutes > 0 && app_profile_ != id && battery_profile_ != id) SetTimer(window_, kProfileTimer, minutes * 60'000u, nullptr);
    update_icon();
    flyout_.update(rows(), linked());
    settings_window_.refresh();
}

// A change by hand wins over focus mode and a switched off screen.
void Controller::changed_by_hand(const std::vector<std::wstring>& ids) {
    remember_levels();
    std::vector<std::wstring> wake;
    for (const std::wstring& id : ids) {
        std::erase_if(before_focus_, [&](const auto& entry) { return entry.first == id; });
        if (std::erase(profile_off_, id)) wake.push_back(id);
    }
    if (!wake.empty()) {
        monitors_.set_profile_power(wake, {});
        sync_warmth();  // left alone while they were off
    }
    active_profile_ = 0;
}

void Controller::wake_profile_screens() {
    if (!profile_off_.empty()) monitors_.set_profile_power(profile_off_, {});
    profile_off_.clear();
}

void Controller::forget_held() {
    held_.reset();
    app_profile_ = battery_profile_ = 0;
    app_screens_.clear();
    cancel_pending();
    watch_exit(nullptr, window_, kForegroundMessage);
    KillTimer(window_, kProfileTimer);
}

void Controller::restore_held() {
    if (!held_) {
        app_profile_ = battery_profile_ = 0;
        app_screens_.clear();
        cancel_pending();
        return;
    }
    if (locked_) {  // nothing is changed behind the lock screen: try again shortly
        SetTimer(window_, kProfileTimer, 5000, nullptr);
        return;
    }
    give_back(Held(std::move(*held_)));
}

void Controller::give_back(const Held& held) {
    if (locked_) return;
    end_idle();
    forget_held();
    before_profile_.reset();
    active_profile_ = 0;
    cancel_ramp();
    gate_.changed();
    // Screens the profile before had switched off go off again, but never the last one.
    std::vector<std::wstring> connected;
    std::vector<bool> off;
    const auto was_off = [&](const std::wstring& id) { return std::find(held.off.begin(), held.off.end(), id) != held.off.end(); };
    for (const MonitorState& monitor : state_.monitors) {
        connected.push_back(monitor.id);
        off.push_back(has(Feature::power) && was_off(monitor.id));
    }
    off = keep_one_on(std::move(off));
    std::vector<std::wstring> wanted_off;
    for (std::size_t i = 0; i < off.size(); ++i) {
        if (off[i]) wanted_off.push_back(connected[i]);
    }
    for (const std::wstring& id : profile_off_) {  // off and no longer listed by Windows
        if (std::find(connected.begin(), connected.end(), id) == connected.end() && was_off(id)) wanted_off.push_back(id);
    }
    const PowerPlan plan = power_plan(connected, wanted_off, profile_off_);
    profile_off_ = plan.off_after;
    if (!plan.wake.empty()) monitors_.set_profile_power(plan.wake, {});
    bool levels = false;
    for (const auto& [id, values] : held.monitors) {
        for (MonitorState& monitor : state_.monitors) {
            if (monitor.id != id || std::find(wanted_off.begin(), wanted_off.end(), id) != wanted_off.end()) continue;
            if (values.level) {
                levels = !held.here_only;
                std::erase_if(before_focus_, [&](const auto& entry) { return entry.first == id; });
            }
            set_values(monitor, values);
        }
    }
    if (!plan.sleep.empty()) monitors_.set_profile_power({}, plan.sleep);
    if (levels) move_panel(linked_level());
    if (focus_) focus_on(focused_);
    if (held.night && night_on() != held.night) switch_night(*held.night);
    if (held.light && light_theme() != *held.light) show_theme(*held.light);
    update_icon();
    flyout_.update(rows(), linked());
    settings_window_.refresh();
    run_schedule();  // a change that fell due meanwhile
    use_battery_profile();  // a program had it for a while
}

void Controller::delete_profile(int id) {
    if (app_profile_ == id || (active_profile_ == id && held_) || pending_profile_ == id) restore_held();
    if (active_profile_ == id) {  // nothing is left to switch its screens back on with
        wake_profile_screens();
        active_profile_ = 0;
    }
    remove_profile(settings_, id);
    if (settings_.get_int("battery", "profile", 0) == id) settings_.set("battery", "profile", "");
    if (settings_.get_int("game", "profile", 0) == id) settings_.set("game", "profile", "");
    save_settings(settings_);
    watch_programs();
    apply_key_settings();  // the keys follow the profiles' places in the list
    flyout_.update(rows(), linked());
}

std::optional<int> Controller::game_profile() const {
    const int id = settings_.get_int("game", "profile", 0);
    if (!has(Feature::profiles) || !has(Feature::game) || id <= 0 || !profile_saved(id)) return std::nullopt;
    return id;
}

// On for one profile at most; turned on here it is taken from another.
Item Controller::only_profile(const wchar_t* row, const char* section, const char* label, const char* detail, int id, std::function<void(int)> chosen) {
    const int now = settings_.get_int(section, "profile", 0);
    Item item = make(Item::Kind::toggle, row + std::to_wstring(id), tr(label));
    item.joined = true;
    item.on = now == id;
    const bool other = now != id && now > 0 && profile_saved(now);
    item.detail = other ? tr("profile_current") + L": " + profile_name(now) : tr(detail);
    item.toggled = [chosen, id](bool on) { chosen(on ? id : 0); };
    return item;
}

void Controller::game_row(std::vector<Item>& items, int id) {
    if (!has(Feature::game)) return;
    items.push_back(only_profile(L"profile.game.", "game", "game", "game_detail", id, [this](int chosen) {
        if (app_profile_) restore_held();
        store("game", "profile", chosen ? std::to_string(chosen) : "");
        watch_programs();
    }));
}

void Controller::watch_programs() {
    const bool awake = awake_by_programs();
    watch_foreground(focus_ || awake || game_profile() || (has(Feature::profiles) && any_profile_apps(settings_)), window_, kForegroundMessage,
                     focus_ || (has(Feature::profiles) && any_profile_here_only(settings_)));
    watch_awake_programs();
    // The program that brought the profile up may just have been taken out of it.
    if (app_profile_ && app_profile_ != game_profile() && profile_apps(settings_, app_profile_).empty()) restore_held();
}

void Controller::on_foreground(HWND window) {
    if (window && cleaning()) return;  // our own black screens
    if (!window) {  // the program that brought a profile up has ended
        if (app_profile_) restore_held();
        return;
    }
    if (awake_by_programs() && keeps_awake(settings_, narrow(program_of(window))) &&
        watch_running(window, window_, kRunningMessage)) {
        update_awake();
    }
    if (focus_) {  // the window that came to the front takes the light with it
        if (!locked_ && !dimmed_) follow_focus(window);
    }
    if (!has(Feature::profiles) || presenting_) return;
    const std::wstring program = program_of(window);
    wchar_t window_class[64]{};
    GetClassNameW(window, window_class, 64);
    if (program.empty() || passing_window(window_class, program)) return;
    auto wanted = profile_for_app(settings_, narrow(program));  // its own profile comes first
    if (const auto game = game_profile(); !wanted && game && game_of(window)) wanted = game;
    const auto screens = wanted && profile_here_only(settings_, *wanted) ? monitors_of(window) : std::vector<std::wstring>{};
    // Gone to another screen: the one it left gets its own values back.
    if (wanted && *wanted == app_profile_ && screens != app_screens_) restore_held();
    if (wanted && *wanted == app_profile_) {
        watch_exit(window, window_, kForegroundMessage);
    } else if (wanted && profile_saved(*wanted)) {
        if (!app_screens_.empty()) restore_held();  // another program on another screen
        app_profile_ = *wanted;
        app_screens_ = screens;
        apply_profile(*wanted, true);
        watch_exit(window, window_, kForegroundMessage);
    } else if (app_profile_) {
        restore_held();
    }
}
void Controller::profiles_page(std::vector<Item>& items) {
    // Contrast, volume and inputs have to be known to be kept.
    if (!details_requested_) {
        details_requested_ = true;
        read_details();
    }
    const auto ids = profile_ids(settings_);
    const auto add = [this, &items] {
        Item item = make(Item::Kind::action, L"profile.add", tr("profile_add"));
        item.anywhere = true;
        item.button = tr("add");
        item.icon = L'\uE710';
        item.quiet = true;
        item.clicked = [this] {
            open_.clear();
            open_.insert(L"profile." + std::to_wstring(add_profile(settings_)));
            save_settings(settings_);
            apply_key_settings();
        };
        items.push_back(item);
    };
    if (ids.empty()) {
        items.push_back(make(Item::Kind::note, L"profile.about", tr("profile_about")));
        add();
        return;
    }
    // A card for each profile; its settings open under it.
    for (const int id : ids) {
        std::wstring summary = tr(id == active_profile_ ? "profile_active" : profile_saved(id) ? "profile_ready" : "profile_empty");
        if (const auto binding = parse_binding(settings_.get(profile_section(id), "key"))) summary += L"  \u00B7  " + binding_name(*binding);
        if (!section(items, L"profile." + std::to_wstring(id), profile_name(id), summary, profile_glyph(profile_icon(settings_, id)))) continue;
        const std::size_t from = items.size();
        profile_rows(items, id);
        join(items, from);
    }
    add();
}

void Controller::profile_rows(std::vector<Item>& items, int id) {
    const std::string section_name = profile_section(id);
    const std::wstring suffix = L"." + std::to_wstring(id);
    Item name = make(Item::Kind::field, L"profile.name" + suffix, tr("name"));
    name.value = widen(settings_.get(section_name, "name"));
    name.placeholder = profile_name(id);
    name.submitted = [this, section_name, shown = name.value](const std::wstring& text) {
        if (text == shown) return;
        store(section_name, "name", narrow(text));
        settings_window_.refresh();
    };
    items.push_back(name);

    Item icon = make(Item::Kind::segments, L"profile.icon" + suffix);
    icon.glyphs = true;
    icon.label = tr("profile_icon");  // not drawn; a screen reader says it
    icon.joined = true;
    for (int i = 0; i < kProfileIcons; ++i) icon.options.push_back(std::wstring(1, profile_glyph(i)));
    icon.selected = profile_icon(settings_, id);
    icon.changed = [this, section_name](int chosen) { store(section_name, "icon", std::to_string(chosen)); };
    items.push_back(icon);

    // Saved before the monitors have answered, contrast and volume would be missing.
    if (!details_ready_) {
        items.push_back(make(Item::Kind::note, L"profile.reading" + suffix, tr("refreshing")));
    } else {
        Item save = make(Item::Kind::action, L"profile.save" + suffix, tr("profile_save"));
        if (profile_saved(id)) save.detail = tr("profile_save_detail");
        save.button = tr("save");
        save.quiet = profile_saved(id);
        save.clicked = [this, id] {
            capture_profile(id);
            flyout_.update(rows(), linked());
        };
        items.push_back(save);
    }
    Item remove = make(Item::Kind::action, L"profile.remove" + suffix, tr("profile_remove"));
    remove.detail = profile_name(id);
    remove.button = tr("remove");
    remove.quiet = remove.removes = true;
    remove.clicked = [this, id] { delete_profile(id); };
    // The rest is about what is in it: nothing yet.
    if (!profile_saved(id)) {
        items.push_back(remove);
        return;
    }
    const bool back = can_go_back(id);
    Item apply = make(Item::Kind::action, L"profile.apply" + suffix, tr(back ? "profile_return" : "profile_apply"));
    if (back) apply.detail = tr("profile_return_detail");
    apply.button = tr(back ? "restore" : "apply");
    apply.clicked = [this, id] { choose_profile(id); };
    items.push_back(apply);

    if (has(Feature::shortcuts)) items.push_back(key_row(L"profile.key" + suffix, tr("shortcut"), section_name, "key"));

    for (const MonitorState& monitor : state_.monitors) profile_monitor_rows(items, id, monitor);
    std::vector<bool> off;
    for (const MonitorState& monitor : state_.monitors) {
        off.push_back(!monitor.internal && profile_monitor(settings_, id, narrow(monitor.id)).off);
    }
    if (keep_one_on(off) != off) items.push_back(make(Item::Kind::note, L"profile.one_on" + suffix, tr("one_stays_on")));

    const auto segments = [&](const wchar_t* row, const char* label, const char* key, const char* first, const char* second,
                              const char* first_label, const char* second_label) {
        Item caption = make(Item::Kind::note, std::wstring(L"n.") + row + suffix, tr(label));
        caption.joined = true;
        items.push_back(caption);
        Item item = make(Item::Kind::segments, row + suffix);
        item.joined = true;
        item.options = {tr("leave"), tr(first_label), tr(second_label)};
        const std::string value = settings_.get(section_name, key);
        item.selected = value == first ? 1 : value == second ? 2 : 0;
        item.changed = [this, section_name, key = std::string(key), first = std::string(first), second = std::string(second)](int index) {
            store(section_name, key, index == 1 ? first : index == 2 ? second : "");
        };
        items.push_back(item);
    };
    const std::string night = settings_.get(section_name, "night"), theme = settings_.get(section_name, "theme");
    const bool nights = has(Feature::night_light), themes = has(Feature::theme);
    std::wstring colours = !nights ? L"" : tr("night_light") + L": " + tr(night == "on" ? "turn_on" : night == "off" ? "turn_off" : "leave");
    if (themes) {
        colours += (nights ? L"  ·  " : L"") + tr("theme") + L": " +
                   tr(theme == "light" ? "tab_light" : theme == "dark" ? "tab_dark" : "leave");
    }
    if ((nights || themes) && section(items, L"fold.colours" + suffix, tr("page_theme"), colours)) {
        if (nights) segments(L"profile.night", "night_light", "night", "on", "off", "turn_on", "turn_off");
        if (themes) segments(L"profile.theme", "theme", "theme", "light", "dark", "tab_light", "tab_dark");
    }

    profile_time_row(items, id);
    std::wstring automatic;
    if (has(Feature::attached) && !profile_set(settings_, id).empty()) automatic += L"  ·  " + tr("attached");
    if (has(Feature::game) && settings_.get_int("game", "profile", 0) == id) automatic += L"  ·  " + tr("game");
    if (has(Feature::battery) && has_battery() && settings_.get_int("battery", "profile", 0) == id) automatic += L"  ·  " + tr("battery");
    for (const std::string& app : profile_apps(settings_, id)) automatic += L"  ·  " + chosen_face(app).name;
    automatic = automatic.empty() ? tr("profile_by_hand") : automatic.substr(5);
    if (section(items, L"fold.auto" + suffix, tr("profile_when"), automatic)) profile_auto_rows(items, id);
    items.push_back(remove);
}

// Leave it, set it, or switch it off; the sliders appear for "set".
void Controller::profile_monitor_rows(std::vector<Item>& items, int id, const MonitorState& monitor) {
    const std::string key = narrow(monitor.id);
    const std::wstring suffix = L"." + std::to_wstring(id) + L"." + monitor.id;
    const ProfileMonitor wanted = profile_monitor(settings_, id, key);
    const auto change = [this, id, key](auto&& edit) {
        ProfileMonitor values = profile_monitor(settings_, id, key);
        edit(values);
        set_profile_monitor(settings_, id, key, values);
        save_settings(settings_);
    };

    const int chosen = wanted.off ? 2 : wanted.level || wanted.contrast || wanted.volume || wanted.input ? 1 : 0;
    const bool full = settings_.get(monitor_section(monitor.id), "off") == "full" && can_full_off(settings_.get(monitor_section(monitor.id), "powers"));
    std::wstring summary = tr(chosen == 2 ? "turn_off" : chosen == 1 ? "profile_set" : "leave");
    if (chosen == 2) summary += L"  ·  " + tr(full ? "off_full" : "off_sleep");
    if (wanted.level) summary += L"  ·  " + tr("brightness") + L" " + level_text(*wanted.level, wanted.shade.value_or(0));
    if (wanted.contrast) summary += L"  ·  " + tr("contrast") + L" " + percent_text(*wanted.contrast);
    // With values to show, "Set" says nothing more.
    if (const std::wstring word = tr("profile_set") + L"  ·  "; chosen == 1 && summary.starts_with(word)) summary.erase(0, word.size());
    if (!section(items, L"fold.monitor." + monitor.id, monitor.label, summary)) return;
    Item mode = make(Item::Kind::segments, L"profile.mode" + suffix);
    mode.joined = true;
    mode.options = {tr("leave"), tr("profile_set")};
    if (can_power(monitor) || wanted.off) mode.options.push_back(tr("turn_off"));
    mode.selected = chosen;
    mode.changed = [this, change, current = current_values(monitor)](int picked) {
        change([&](ProfileMonitor& values) {
            values = {};
            values.off = picked == 2;
            if (picked == 1) {  // start from what the monitor shows now; the input only when asked
                values.level = current.level;
                values.shade = current.shade;
                values.contrast = current.contrast;
                values.volume = current.volume;
            }
        });
    };
    items.push_back(mode);
    if (chosen == 2) {
        // How it goes off belongs to the monitor: said here, changed there.
        const bool choice = can_full_off(settings_.get(monitor_section(monitor.id), "powers"));
        const std::wstring method = tr("off_mode") + L": " + tr(full ? "off_full" : "off_sleep");
        Item how = make(choice ? Item::Kind::action : Item::Kind::note, L"profile.off" + suffix, choice ? method : method + L". " + tr("off_here_only"));
        if (choice) {
            how.detail = tr(full ? "off_here_full" : "off_here_sleep");
            how.icon = L'\uE946';
            how.quiet = true;
            how.button = tr("key_change");
            how.clicked = [this, id = monitor.id] { open_off_method(id); };
        }
        how.joined = true;
        items.push_back(how);
    }
    if (chosen != 1) return;
    const auto slider = [&](const wchar_t* name, const char* label, std::optional<int> ProfileMonitor::*value) {
        if (!(wanted.*value)) return;
        Item item = make(Item::Kind::slider, name + suffix, tr(label));
        item.joined = true;
        item.level = *(wanted.*value);
        item.changed = [change, value](int percent) { change([&](ProfileMonitor& values) { values.*value = percent; }); };
        items.push_back(item);
    };
    if (wanted.level) {
        Item level = make(Item::Kind::slider, L"profile.level" + suffix, tr("brightness"));
        level.joined = true;
        level.level = *wanted.level;
        level.changed = [this, change, shaded = wanted.shade.value_or(0) > 0](int percent) {
            change([&](ProfileMonitor& values) { values.level = percent; });
            if (shaded && percent > 0) settings_window_.refresh();
        };
        items.push_back(level);
    }
    if (wanted.level && has(Feature::dimming) && !monitor.software) {
        Item shade = make(Item::Kind::slider, L"profile.shade" + suffix, tr("dimming"));
        shade.joined = true;
        shade.detail = tr("dimming_detail");
        shade.level = wanted.shade.value_or(0);
        shade.changed = [this, change, lit = *wanted.level > 0](int percent) {
            change([&](ProfileMonitor& values) {
                values.shade = percent;
                if (percent > 0) values.level = 0;
            });
            if (lit && percent > 0) settings_window_.refresh();
        };
        items.push_back(shade);
    }
    if (has(Feature::contrast)) slider(L"profile.contrast", "contrast", &ProfileMonitor::contrast);
    if (has(Feature::volume)) slider(L"profile.volume", "volume", &ProfileMonitor::volume);

    for (const MonitorDetails& details : details_) {
        if (!has(Feature::input) || details.id != monitor.id || details.inputs.empty()) continue;
        Item input = make(Item::Kind::choice, L"profile.input" + suffix, tr("input"));
        input.joined = true;
        input.options.push_back(tr("leave"));
        for (std::size_t i = 0; i < details.inputs.size(); ++i) {
            input.options.push_back(input_label(monitor.id, details.inputs[i]));
            if (wanted.input == details.inputs[i]) input.selected = static_cast<int>(i) + 1;
        }
        input.changed = [change, inputs = details.inputs](int chosen) {
            change([&](ProfileMonitor& values) {
                values.input = chosen > 0 && chosen <= static_cast<int>(inputs.size())
                                   ? std::optional<int>(inputs[chosen - 1]) : std::nullopt;
            });
        };
        items.push_back(input);
    }
}

void Controller::profile_time_row(std::vector<Item>& items, int id) {
    const std::string section = profile_section(id);
    const std::wstring suffix = L"." + std::to_wstring(id);
    constexpr int kMinutes[] = {0, 15, 30, 60, 120};
    Item time = make(Item::Kind::choice, L"profile.minutes" + suffix, tr("profile_for"));
    time.joined = true;
    time.options = {tr("profile_stays")};
    for (const int minutes : {15, 30, 60, 120}) time.options.push_back(std::to_wstring(minutes) + L" " + tr("minutes_short"));
    for (int i = 0; i < 5; ++i) {
        if (settings_.get_int(section, "minutes", 0) == kMinutes[i]) time.selected = i;
    }
    time.changed = [this, section, kMinutes](int chosen) {
        if (chosen >= 0 && chosen < 5) store(section, "minutes", std::to_string(kMinutes[chosen]));
    };
    time.detail = tr(time.selected == 0 ? "profile_for_stays" : "profile_for_ends");
    items.push_back(time);
    // It stays, but its brightness only until the next time of day.
    if (time.selected == 0 && schedule_on() && !paused_) {
        if (const auto state = schedule_state(schedule_entries(settings_))) {
            Item next = make(Item::Kind::note, L"profile.until" + suffix, tr("profile_until") + L" " + clock_of(std::time(nullptr) + state->wait_seconds + 30));
            next.joined = true;
            items.push_back(next);
        }
    }
}

// What brings it up without a press.
void Controller::profile_auto_rows(std::vector<Item>& items, int id) {
    const std::string section = profile_section(id);
    const std::wstring suffix = L"." + std::to_wstring(id);
    game_row(items, id);
    battery_row(items, id);
    attached_row(items, id);

    Item add = program_choice(L"profile.app.add" + suffix, "profile_app_add", id, profile_apps(settings_, id));
    add.detail = tr("profile_app_detail");
    items.push_back(add);
    for (const std::string& app : profile_apps(settings_, id)) {
        items.push_back(chosen_program(L"profile.app" + suffix + L"." + widen(app), app, [this, id, app] { remove_profile_app(settings_, id, app); }));
        items.back().under = add.id;
    }
    if (!profile_apps(settings_, id).empty() && state_.monitors.size() > 1) {
        Item here = make(Item::Kind::toggle, L"profile.here" + suffix, tr("here_only"));
        here.detail = tr("here_only_detail");
        here.joined = true;
        here.on = profile_here_only(settings_, id);
        here.toggled = [this, section](bool on) {
            if (app_profile_) restore_held();  // comes up again, as chosen now, with its program
            store(section, "here_only", on ? "1" : "");
            watch_programs();
        };
        items.push_back(here);
    }
}

}  // namespace monilux
