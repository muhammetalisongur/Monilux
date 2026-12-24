// Profiles: named sets of levels, night light and theme, and their page.
#include "app/controller.h"

#include <algorithm>
#include <iterator>

#include "app/key_names.h"
#include "app/language.h"
#include "core/profiles.h"
#include "platform/appearance.h"
#include "platform/programs.h"
#include "platform/system.h"

namespace monilux {
namespace {

// Briefcase, film, game pad, sun, moon, book, microphone, music, code, coffee.
constexpr wchar_t kProfileGlyphs[] = {0xE821, 0xE8B2, 0xE7FC, 0xE706, 0xE708, 0xE736, 0xE720, 0xEC4F, 0xE943, 0xEC32};
static_assert(std::size(kProfileGlyphs) == kProfileIcons);

Item make(Item::Kind kind, const std::wstring& id, std::wstring label = {}) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

}  // namespace

std::wstring Controller::profile_name(int id) const {
    const std::wstring own = widen(settings_.get(profile_section(id), "name"));
    if (!own.empty()) return own;
    constexpr const char* standard[] = {"profile_work", "profile_film", "profile_game"};
    return id <= 3 ? tr(standard[id - 1]) : tr("profile") + L" " + std::to_wstring(id);
}

bool Controller::profile_saved(int id) const { return profile_has_content(settings_, id); }

std::vector<int> Controller::saved_profiles() const {
    std::vector<int> ids = profile_ids(settings_);
    std::erase_if(ids, [this](int id) { return !profile_saved(id); });
    return ids;
}

// What one monitor shows now, as a profile would keep it.
ProfileMonitor Controller::current_values(const MonitorState& monitor) const {
    ProfileMonitor values;
    values.level = monitor.percent;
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
        set_profile_monitor(settings_, id, narrow(monitor.id), values);
    }
    store(profile_section(id), "saved", "1");
}

// Only what differs is written: every DDC/CI write takes tens of milliseconds.
void Controller::set_values(MonitorState& monitor, const ProfileMonitor& values) {
    if (values.level) {
        monitor.percent = *values.level;
        write(monitor);
    }
    if (monitor.internal) return;
    MonitorDetails* details = nullptr;
    for (MonitorDetails& found : details_) {
        if (found.id == monitor.id) details = &found;
    }
    const auto feature = [&](std::uint8_t code, std::optional<int> wanted, std::optional<int> MonitorDetails::*known) {
        if (!wanted || (details && details->*known == *wanted)) return;
        monitors_.set_feature(monitor.id, code, *wanted);
        if (details) details->*known = *wanted;
    };
    feature(vcp::kContrast, values.contrast, &MonitorDetails::contrast);
    feature(vcp::kVolume, values.volume, &MonitorDetails::volume);
    if (values.input && (!details || details->input != *values.input)) {
        monitors_.set_raw(monitor.id, vcp::kInput, static_cast<std::uint32_t>(*values.input));
        if (details) details->input = *values.input;
    }
}

void Controller::apply_profile(int id) { apply_profile(id, settings_.get_int(profile_section(id), "minutes", 0) > 0); }

// Applied once: the schedule takes over again at its next change.
void Controller::apply_profile(int id, bool hold) {
    if (locked_ || !profile_saved(id)) return;
    end_idle();
    const std::string section = profile_section(id);
    if (!hold) {
        forget_held();
    } else if (!held_) {  // a second temporary profile still goes back to the first state
        Held held;
        for (const MonitorState& monitor : state_.monitors) held.monitors.emplace_back(monitor.id, current_values(monitor));
        held.night = night_light();
        held.light = apps_are_light();
        held_ = std::move(held);
    }
    cancel_ramp();
    gate_.changed();

    std::vector<bool> off;
    for (const MonitorState& monitor : state_.monitors) {
        off.push_back(!monitor.internal && profile_monitor(settings_, id, narrow(monitor.id)).off);
    }
    off = keep_one_on(std::move(off));
    std::vector<std::wstring> wake, sleep;
    for (std::size_t i = 0; i < state_.monitors.size(); ++i) {
        const std::wstring& monitor = state_.monitors[i].id;
        const bool was_off = std::find(profile_off_.begin(), profile_off_.end(), monitor) != profile_off_.end();
        if (off[i] && !was_off) sleep.push_back(monitor);
        if (!off[i] && was_off) wake.push_back(monitor);
    }
    std::erase_if(profile_off_, [&](const std::wstring& monitor) { return std::find(wake.begin(), wake.end(), monitor) != wake.end(); });
    profile_off_.insert(profile_off_.end(), sleep.begin(), sleep.end());
    if (!wake.empty()) monitors_.set_profile_power(wake, {});

    for (std::size_t i = 0; i < state_.monitors.size(); ++i) {
        if (!off[i]) set_values(state_.monitors[i], profile_monitor(settings_, id, narrow(state_.monitors[i].id)));
    }
    if (!sleep.empty()) monitors_.set_profile_power({}, sleep);
    move_panel(linked_level());
    const std::string night = settings_.get(section, "night");
    if (night == "on" || night == "off") set_night_light(night == "on");
    const std::string theme = settings_.get(section, "theme");
    if (theme == "light" || theme == "dark") show_theme(theme == "light");

    active_profile_ = id;
    KillTimer(window_, kProfileTimer);
    const int minutes = std::clamp(settings_.get_int(section, "minutes", 0), 0, 24 * 60);
    if (hold && minutes > 0 && app_profile_ != id) SetTimer(window_, kProfileTimer, minutes * 60'000u, nullptr);
    update_icon();
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
}

void Controller::forget_held() {
    held_.reset();
    app_profile_ = 0;
    watch_exit(nullptr, window_, kForegroundMessage);
    KillTimer(window_, kProfileTimer);
}

void Controller::restore_held() {
    if (!held_) return;
    const Held held = std::move(*held_);
    forget_held();
    active_profile_ = 0;
    gate_.changed();
    if (!profile_off_.empty()) monitors_.set_profile_power(profile_off_, {});
    profile_off_.clear();
    for (const auto& [id, values] : held.monitors) {
        for (MonitorState& monitor : state_.monitors) {
            if (monitor.id == id) set_values(monitor, values);
        }
    }
    move_panel(linked_level());
    if (held.night && night_light() != held.night) set_night_light(*held.night);
    if (held.light && apps_are_light() != *held.light) show_theme(*held.light);
    update_icon();
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
    run_schedule();  // a change that fell due meanwhile
}

void Controller::watch_programs() {
    watch_foreground(any_profile_apps(settings_), window_, kForegroundMessage);
}

void Controller::on_foreground(HWND window) {
    if (!window) {  // the program that brought a profile up has ended
        if (app_profile_) restore_held();
        return;
    }
    const std::wstring program = program_of(window);
    if (program.empty()) return;
    const auto wanted = profile_for_app(settings_, narrow(program));
    if (wanted && *wanted != app_profile_ && profile_saved(*wanted)) {
        app_profile_ = *wanted;
        apply_profile(*wanted, true);
        watch_exit(window, window_, kForegroundMessage);
    } else if (!wanted && app_profile_) {
        restore_held();
    }
}

void Controller::profiles_page(std::vector<Item>& items) {
    // Contrast, volume and inputs have to be known to be kept.
    if (!details_requested_) {
        details_requested_ = true;
        monitors_.read_details(kDetailsMessage);
    }
    const auto ids = profile_ids(settings_);
    const auto add = [this, &items] {
        Item item = make(Item::Kind::action, L"profile.add", tr("profile_add"));
        item.button = tr("add");
        item.quiet = true;
        item.clicked = [this] {
            selected_profile_ = add_profile(settings_);
            save_settings(settings_);
        };
        items.push_back(item);
    };
    if (ids.empty()) {
        add();
        return;
    }
    if (std::find(ids.begin(), ids.end(), selected_profile_) == ids.end()) selected_profile_ = ids.front();
    const int id = selected_profile_;
    const std::string section = profile_section(id);
    const std::wstring suffix = L"." + std::to_wstring(id);

    Item selector = make(ids.size() <= 4 ? Item::Kind::segments : Item::Kind::choice, L"profile.select", tr("profile"));
    for (std::size_t i = 0; i < ids.size(); ++i) {
        selector.options.push_back(profile_name(ids[i]));
        if (ids[i] == id) selector.selected = static_cast<int>(i);
    }
    selector.changed = [this, ids](int chosen) {
        if (chosen < static_cast<int>(ids.size())) selected_profile_ = ids[chosen];
    };
    items.push_back(selector);

    Item name = make(Item::Kind::field, L"profile.name" + suffix, tr("name"));
    name.value = widen(settings_.get(section, "name"));
    name.placeholder = profile_name(id);
    name.submitted = [this, section, shown = name.value](const std::wstring& text) {
        if (text == shown) return;
        store(section, "name", narrow(text));
        settings_window_.refresh();
    };
    items.push_back(name);

    Item icon = make(Item::Kind::segments, L"profile.icon" + suffix);
    icon.glyphs = true;
    icon.joined = true;
    for (const wchar_t symbol : kProfileGlyphs) icon.options.push_back(std::wstring(1, symbol));
    icon.selected = profile_icon(settings_, id);
    icon.changed = [this, section](int chosen) { store(section, "icon", std::to_string(chosen)); };
    items.push_back(icon);

    // Saved before the monitors have answered, contrast and volume would be missing.
    if (!details_ready_) {
        items.push_back(make(Item::Kind::note, L"profile.reading" + suffix, tr("refreshing")));
    } else {
        Item save = make(Item::Kind::action, L"profile.save" + suffix, tr("profile_save"));
        save.detail = tr(profile_saved(id) ? "profile_save_detail" : "profile_empty");
        save.button = tr("save");
        save.quiet = profile_saved(id);
        save.clicked = [this, id] { capture_profile(id); };
        items.push_back(save);
    }
    if (profile_saved(id)) {
        Item apply = make(Item::Kind::action, L"profile.apply" + suffix, tr("profile_apply"));
        apply.button = tr("apply");
        apply.clicked = [this, id] { apply_profile(id); };
        items.push_back(apply);
    }

    Item key = make(Item::Kind::key, L"profile.key" + suffix, tr("shortcut"));
    const auto binding = parse_binding(settings_.get(section, "key"));
    key.value = binding ? binding_name(*binding) : tr("key_none");
    key.button = tr("key_change");
    key.captured = [this, section](std::optional<KeyBinding> chosen) {
        store(section, "key", chosen ? to_string(*chosen) : "");
    };
    items.push_back(key);

    for (const MonitorState& monitor : state_.monitors) profile_monitor_rows(items, id, monitor);

    const auto segments = [&](const wchar_t* row, const char* label, const char* key, const char* first, const char* second,
                              const char* first_label, const char* second_label) {
        items.push_back(make(Item::Kind::heading, std::wstring(L"h.") + row + suffix, tr(label)));
        Item item = make(Item::Kind::segments, row + suffix);
        item.options = {tr("leave"), tr(first_label), tr(second_label)};
        const std::string value = settings_.get(section, key);
        item.selected = value == first ? 1 : value == second ? 2 : 0;
        item.changed = [this, section, key = std::string(key), first = std::string(first), second = std::string(second)](int index) {
            store(section, key, index == 1 ? first : index == 2 ? second : "");
        };
        items.push_back(item);
    };
    segments(L"profile.night", "night_light", "night", "on", "off", "turn_on", "turn_off");
    segments(L"profile.theme", "theme", "theme", "light", "dark", "theme_light", "theme_dark");

    profile_auto_rows(items, id);

    items.push_back(make(Item::Kind::heading, L"h.profile.list", tr("page_profiles")));
    add();
    Item remove = make(Item::Kind::action, L"profile.remove" + suffix, profile_name(id));
    remove.button = tr("remove");
    remove.quiet = true;
    remove.clicked = [this, id] {
        remove_profile(settings_, id);
        save_settings(settings_);
        watch_programs();
    };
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

    items.push_back(make(Item::Kind::heading, L"h.profile.monitor" + suffix, monitor.label));
    Item mode = make(Item::Kind::segments, L"profile.mode" + suffix);
    mode.options = {tr("leave"), tr("profile_set")};
    if (!monitor.internal) mode.options.push_back(tr("turn_off"));
    mode.selected = wanted.off ? 2 : wanted.level || wanted.contrast || wanted.volume || wanted.input ? 1 : 0;
    mode.changed = [this, change, current = current_values(monitor)](int chosen) {
        change([&](ProfileMonitor& values) {
            values = {};
            values.off = chosen == 2;
            if (chosen == 1) {  // start from what the monitor shows now; the input only when asked
                values.level = current.level;
                values.contrast = current.contrast;
                values.volume = current.volume;
            }
        });
    };
    items.push_back(mode);
    if (mode.selected != 1) return;

    const auto slider = [&](const wchar_t* name, const char* label, std::optional<int> ProfileMonitor::*value) {
        if (!(wanted.*value)) return;
        Item item = make(Item::Kind::slider, name + suffix, tr(label));
        item.joined = true;
        item.level = *(wanted.*value);
        item.changed = [change, value](int percent) { change([&](ProfileMonitor& values) { values.*value = percent; }); };
        items.push_back(item);
    };
    slider(L"profile.level", "brightness", &ProfileMonitor::level);
    slider(L"profile.contrast", "contrast", &ProfileMonitor::contrast);
    slider(L"profile.volume", "volume", &ProfileMonitor::volume);

    for (const MonitorDetails& details : details_) {
        if (details.id != monitor.id || details.inputs.empty()) continue;
        Item input = make(Item::Kind::choice, L"profile.input" + suffix, tr("input"));
        input.joined = true;
        input.options.push_back(tr("leave"));
        for (std::size_t i = 0; i < details.inputs.size(); ++i) {
            input.options.push_back(input_name(details.inputs[i]));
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

void Controller::profile_auto_rows(std::vector<Item>& items, int id) {
    const std::string section = profile_section(id);
    const std::wstring suffix = L"." + std::to_wstring(id);
    items.push_back(make(Item::Kind::heading, L"h.profile.auto" + suffix, tr("profile_auto")));

    constexpr int kMinutes[] = {0, 15, 30, 60, 120};
    Item time = make(Item::Kind::choice, L"profile.minutes" + suffix, tr("profile_for"));
    time.options = {tr("profile_stays")};
    for (const int minutes : {15, 30, 60, 120}) time.options.push_back(std::to_wstring(minutes) + L" " + tr("minutes_short"));
    for (int i = 0; i < 5; ++i) {
        if (settings_.get_int(section, "minutes", 0) == kMinutes[i]) time.selected = i;
    }
    time.changed = [this, section, kMinutes](int chosen) {
        if (chosen >= 0 && chosen < 5) store(section, "minutes", std::to_string(kMinutes[chosen]));
    };
    items.push_back(time);

    for (const std::string& app : profile_apps(settings_, id)) {
        Item item = make(Item::Kind::action, L"profile.app" + suffix + L"." + widen(app), widen(app));
        item.joined = true;
        item.button = tr("remove");
        item.quiet = true;
        item.clicked = [this, id, app] {
            remove_profile_app(settings_, id, app);
            save_settings(settings_);
            watch_programs();
        };
        items.push_back(item);
    }
    Item add = make(Item::Kind::choice, L"profile.app.add" + suffix, tr("profile_app_add"));
    add.detail = tr("profile_app_detail");
    add.joined = true;
    const auto programs = open_programs();
    add.options = programs;
    add.options.insert(add.options.begin(), tr("choose"));
    add.changed = [this, id, programs](int chosen) {
        if (chosen <= 0 || chosen > static_cast<int>(programs.size())) return;
        add_profile_app(settings_, id, narrow(programs[chosen - 1]));
        save_settings(settings_);
        watch_programs();
    };
    items.push_back(add);
}

}  // namespace monilux
