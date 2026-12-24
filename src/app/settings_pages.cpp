// What the settings window shows and what its rows change.
#include "app/controller.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <cwchar>

#include "app/key_names.h"
#include "app/language.h"
#include "core/clock_schedule.h"
#include "core/schedule.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr wchar_t kDefaultServer[] = L"photon.komoot.io";
constexpr std::size_t kShortestQuery = 2;
constexpr const char* kPeriodLabels[kPeriods] = {"sunrise", "solar_noon", "sunset_start", "dusk", "night"};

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
    settings_window_.open();
    refresh();
}

std::vector<std::wstring> Controller::page_names() const {
    return {tr("page_general"), tr("page_monitors"), tr("page_sun"), tr("page_theme"), tr("page_profiles"), tr("page_keys"),
            tr("page_about")};
}

std::vector<Item> Controller::page_items(int page) {
    std::vector<Item> items;
    switch (page) {
    case 0: general_page(items); break;
    case 1: monitors_page(items); break;
    case 2: sun_page(items); break;
    case 3: theme_page(items); break;
    case 4: profiles_page(items); break;
    case 5: keys_page(items); break;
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
    items.push_back(language);

    Item autostart = make(Item::Kind::toggle, L"autostart", tr("autostart"));
    autostart.on = autostart_enabled();
    autostart.toggled = [](bool on) { set_autostart(on); };
    items.push_back(autostart);
    items.push_back(toggle(L"linked", "linked", "flyout", "linked", false, [this] {
        linked_ = settings_.get_int("flyout", "linked", 0) != 0;
        flyout_.update(rows(), linked_);
    }));

    Item pause = toggle(L"pause", "pause_fullscreen", "general", "pause_fullscreen", true, [this] { run_schedule(); });
    pause.detail = tr("pause_fullscreen_detail");
    items.push_back(pause);

    items.push_back(make(Item::Kind::heading, L"h.tray", tr("tray_icon")));
    const auto style = parse_tray_style(settings_.get("tray", "style"));
    Item icon = make(Item::Kind::choice, L"tray.style", tr("tray_icon"));
    icon.options = {L"Monilux", tr("icon_sun"), tr("icon_monitor")};
    icon.selected = static_cast<int>(style);
    icon.changed = [this](int index) {
        store("tray", "style", std::string(to_string(static_cast<TrayStyle>(index))));
        update_icon();
    };
    items.push_back(icon);
    // How the icon answers a change of brightness. Monilux's own icon has a knob that can
    // stay, move or glide; the Windows ones stay or move.
    const bool own = style == TrayStyle::monilux;
    const bool knob = settings_.get_int("tray", "knob", 1) != 0;
    const bool animate = settings_.get_int("tray", "animate", 0) != 0;
    Item motion = make(Item::Kind::choice, L"tray.motion", tr("icon_motion"));
    if (own) motion.options = {tr("motion_still"), tr("motion_jump"), tr("motion_glide")};
    else motion.options = {tr("motion_still"), tr(style == TrayStyle::sun ? "motion_spin" : "motion_pulse")};
    motion.selected = own ? (!knob ? 0 : animate ? 2 : 1) : (animate ? 1 : 0);
    motion.changed = [this, own](int index) {
        if (own) store("tray", "knob", index ? "1" : "0");
        store("tray", "animate", index == (own ? 2 : 1) ? "1" : "0");
        update_icon();
    };
    items.push_back(motion);
}

void Controller::monitors_page(std::vector<Item>& items) {
    if (state_.monitors.empty()) {
        items.push_back(make(Item::Kind::note, L"none", tr("no_monitors")));
        return;
    }
    // One monitor at a time.
    std::size_t index = 0;
    for (std::size_t i = 0; i < state_.monitors.size(); ++i) {
        if (state_.monitors[i].id == selected_monitor_) index = i;
    }
    if (state_.monitors.size() > 1) {
        Item selector = make(state_.monitors.size() <= 3 ? Item::Kind::segments : Item::Kind::choice, L"monitor.select", tr("monitor"));
        for (const auto& monitor : state_.monitors) selector.options.push_back(monitor.label);
        selector.selected = static_cast<int>(index);
        selector.changed = [this](int chosen) {
            if (chosen < static_cast<int>(state_.monitors.size())) selected_monitor_ = state_.monitors[chosen].id;
        };
        items.push_back(selector);
    }

    const MonitorState& monitor = state_.monitors[index];
    const std::wstring id = monitor.id;
    const std::string section = monitor_section(id);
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
    name.value = widen(settings_.get(section, "name"));
    name.placeholder = monitor.default_label;
    name.submitted = [this, section, shown = name.value](const std::wstring& text) {
        if (text == shown) return;
        store(section, "name", narrow(text));
        apply_monitor_settings();
        flyout_.update(rows(), linked_);
        settings_window_.refresh();
    };
    items.push_back(name);

    Item shown = row(Item::Kind::toggle, L"shown", "show_in_panel");
    shown.on = !monitor.hidden;
    shown.toggled = [this, section](bool on) {
        store(section, "hidden", on ? "0" : "1");
        apply_monitor_settings();
        flyout_.update(rows(), linked_);
    };
    items.push_back(shown);

    Item level = row(Item::Kind::slider, L"level", "brightness");
    level.level = monitor.percent;
    level.changed = [this, with_monitor](int percent) {
        with_monitor([&](MonitorState& found) {
            gate_.changed();
            found.percent = percent;
            write(found);
            update_icon();
            flyout_.update(rows(), linked_);
        });
    };
    items.push_back(level);
    if (monitor.internal) return;

    MonitorDetails* details = nullptr;
    for (auto& found : details_) {
        if (found.id == id) details = &found;
    }
    if (!details_requested_) {
        details_requested_ = true;
        monitors_.read_details(kDetailsMessage);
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
        slider(L"contrast", "contrast", vcp::kContrast, &MonitorDetails::contrast);
        slider(L"volume", "volume", vcp::kVolume, &MonitorDetails::volume);
        if (details->muted) {
            Item mute = row(Item::Kind::toggle, L"mute", "mute");
            mute.on = *details->muted;
            mute.toggled = [this, id](bool on) {
                for (auto& found : details_) {
                    if (found.id == id) found.muted = on;
                }
                monitors_.set_raw(id, vcp::kMute, on ? 1 : 2);
            };
            items.push_back(mute);
        }
        if (!details->inputs.empty()) {
            Item input = row(Item::Kind::choice, L"input", "input");
            input.detail = tr("input_detail");
            for (std::size_t i = 0; i < details->inputs.size(); ++i) {
                input.options.push_back(input_name(details->inputs[i]));
                if (details->inputs[i] == details->input) input.selected = static_cast<int>(i);
            }
            input.changed = [this, id, inputs = details->inputs](int chosen) {
                if (chosen >= static_cast<int>(inputs.size())) return;
                for (auto& found : details_) {
                    if (found.id != id || found.input == inputs[chosen]) continue;
                    found.input = inputs[chosen];
                    monitors_.set_raw(id, vcp::kInput, inputs[chosen]);
                }
            };
            items.push_back(input);
        }
    }

    items.push_back(row(Item::Kind::heading, L"h.range", "range"));
    const LevelRange range = range_of(monitor);
    const auto limit = [&](const wchar_t* key, const char* label, const char* setting, int current) {
        Item item = row(Item::Kind::slider, key, label);
        item.level = current;
        item.changed = [this, section, setting = std::string(setting), with_monitor](int value) {
            store(section, setting, std::to_string(value));
            with_monitor([&](MonitorState& found) {
                gate_.changed();
                write(found);
            });
        };
        items.push_back(item);
    };
    limit(L"min", "lowest", "min", range.low);
    limit(L"max", "highest", "max", range.high);
    items.push_back(row(Item::Kind::note, L"range.note", "range_detail"));

    Item power = row(Item::Kind::toggle, L"power", "power_lock");
    power.detail = tr("power_lock_detail");
    power.on = settings_.get_int(section, "power", 0) != 0;
    power.toggled = [this, section](bool on) { store(section, "power", on ? "1" : "0"); };
    items.push_back(power);
}

void Controller::sun_page(std::vector<Item>& items) {
    Item mode = make(Item::Kind::segments, L"schedule.mode");
    mode.options = {tr("mode_off"), tr("mode_sun"), tr("mode_clock")};
    const std::string current = schedule_mode();
    mode.selected = current == "sun" ? 1 : current == "clock" ? 2 : 0;
    mode.changed = [this](int index) {
        constexpr const char* names[] = {"off", "sun", "clock"};
        settings_.set("schedule", "mode", names[index]);
        store("schedule", "applied", "0");  // apply the level in force at once
        bad_time_ = false;
        run_schedule();
    };
    items.push_back(mode);
    if (mode.selected == 1) sun_rows(items);
    else if (mode.selected == 2) clock_rows(items);
    else items.push_back(make(Item::Kind::note, L"schedule.off", tr("schedule_off")));
}

void Controller::location_rows(std::vector<Item>& items) {
    const auto at = position();
    const std::string method = settings_.get("location", "method", "search");

    items.push_back(make(Item::Kind::heading, L"h.location", tr("location")));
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
        chosen.quiet = true;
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
                    run_schedule();
                }
                settings_window_.refresh();
            };
            items.push_back(field);
        };
        coordinate(L"location.latitude", "latitude", "latitude", 90);
        coordinate(L"location.longitude", "longitude", "longitude", 180);
    }
    if (!search_status_.empty()) items.push_back(make(Item::Kind::note, L"search.status", tr(search_status_.c_str())));
}

void Controller::levels_target_row(std::vector<Item>& items) {
    Item target = make(Item::Kind::choice, L"levels.target", tr("levels_for"));
    target.options.push_back(tr("all_monitors"));
    for (const auto& monitor : state_.monitors) target.options.push_back(monitor.label);
    if (levels_target_ > static_cast<int>(state_.monitors.size())) levels_target_ = 0;
    target.selected = levels_target_;
    target.changed = [this](int index) { levels_target_ = index; };
    items.push_back(target);
}

void Controller::sun_rows(std::vector<Item>& items) {
    location_rows(items);
    // Nothing below makes sense before there is a location.
    const auto at = position();
    if (!at) {
        items.push_back(make(Item::Kind::note, L"sun.first", tr("needs_location")));
        return;
    }
    items.push_back(make(Item::Kind::heading, L"h.levels", tr("levels")));
    levels_target_row(items);

    const std::string section = levels_target_ ? monitor_section(state_.monitors[levels_target_ - 1].id) : "sun";
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    for (int p = 0; p < kPeriods; ++p) {
        const auto period = static_cast<Period>(p);
        Item level = make(Item::Kind::slider, (L"period." + std::to_wstring(levels_target_) + L"." + std::to_wstring(p)).c_str(),
                          tr(kPeriodLabels[p]));
        // Today's time of this period, offset included.
        if (auto start = period_start(period, now, at->latitude, at->longitude)) {
            const char* offset = period == Period::sunrise ? "offset_sunrise" : period == Period::solar_noon ? "" : "offset_sunset";
            const std::time_t when = *start + settings_.get_int("sun", offset, 0) * 60;
            std::tm local{};
            if (localtime_s(&local, &when) == 0) level.detail = widen(format_time(local.tm_hour * 60 + local.tm_min));
        }
        const int common = settings_.get_int("sun", period_key(period), default_level(period));
        level.level = settings_.get_int(section, period_key(period), common);
        level.changed = [this, section, period](int value) { store(section, period_key(period), std::to_string(value)); };
        items.push_back(level);
    }

    items.push_back(make(Item::Kind::heading, L"h.offsets", tr("offsets")));
    const auto offset = [&](const wchar_t* id, const char* label, const char* key) {
        Item field = make(Item::Kind::field, id, tr(label));
        field.field_kind = FieldKind::number;
        field.value = std::to_wstring(settings_.get_int("sun", key, 0));
        field.submitted = [this, key = std::string(key), shown = field.value](const std::wstring& text) {
            if (text == shown) return;
            store("sun", key, std::to_string(std::clamp(static_cast<int>(std::wcstol(text.c_str(), nullptr, 10)), -180, 180)));
            run_schedule();
            settings_window_.refresh();
        };
        items.push_back(field);
    };
    offset(L"offset.sunrise", "sunrise", "offset_sunrise");
    offset(L"offset.sunset", "sunset_start", "offset_sunset");
    items.push_back(make(Item::Kind::note, L"offset.note", tr("offset_detail")));
}

void Controller::clock_rows(std::vector<Item>& items) {
    items.push_back(make(Item::Kind::heading, L"h.times", tr("levels")));
    const auto times = parse_times(settings_.get("clock", "times"));
    if (!times.empty()) levels_target_row(items);
    else items.push_back(make(Item::Kind::note, L"times.none", tr("no_times")));

    const std::string section = levels_target_ && !times.empty() ? monitor_section(state_.monitors[levels_target_ - 1].id) : "clock";
    for (const int minute : times) {
        const std::string time = format_time(minute);
        const std::string key = (section == "clock" ? "level." : "clock.") + time;
        Item level = make(Item::Kind::slider, (L"time." + std::to_wstring(levels_target_) + L"." + widen(time)).c_str(), widen(time));
        level.level = settings_.get_int(section, key, settings_.get_int("clock", "level." + time, 50));
        level.changed = [this, section, key](int value) { store(section, key, std::to_string(value)); };
        level.button = L"\u2715";
        level.clicked = [this, minute] {
            auto left = parse_times(settings_.get("clock", "times"));
            std::erase(left, minute);
            settings_.set("clock", "times", format_times(left));
            store("schedule", "applied", "0");
            run_schedule();
        };
        items.push_back(level);
    }

    Item add = make(Item::Kind::field, L"time.add", tr("add_time"));
    add.field_kind = FieldKind::time;
    add.placeholder = L"07:30";
    add.button = tr("add");
    add.clears = true;
    add.submitted = [this](const std::wstring& text) {
        if (text.empty()) return;
        const auto minute = parse_time(narrow(text));
        bad_time_ = !minute;
        if (minute) {
            auto all = parse_times(settings_.get("clock", "times"));
            add_time(all, *minute);
            settings_.set("clock", "times", format_times(all));
            store("schedule", "applied", "0");
            run_schedule();
        }
        settings_window_.refresh();
    };
    items.push_back(add);
    if (bad_time_) items.push_back(make(Item::Kind::note, L"time.bad", tr("bad_time")));
}

void Controller::keys_page(std::vector<Item>& items) {
    Item brightness = toggle(L"keys.brightness", "brightness_keys", "keys", "brightness", true, [this] { apply_key_settings(); });
    brightness.detail = tr("brightness_keys_detail");
    items.push_back(brightness);

    const struct { const wchar_t* id; const char* label; const char* key; } actions[] = {
        {L"keys.up", "key_up", "up"}, {L"keys.down", "key_down", "down"}, {L"keys.toggle", "key_power", "toggle"}};
    for (const auto& action : actions) {
        Item item = make(Item::Kind::key, action.id, tr(action.label));
        const auto binding = parse_binding(settings_.get("keys", action.key));
        item.value = binding ? binding_name(*binding) : tr("key_none");
        item.button = tr("key_change");
        item.captured = [this, key = std::string(action.key)](std::optional<KeyBinding> binding) {
            store("keys", key, binding ? to_string(*binding) : "");
        };
        items.push_back(item);
    }
}

void Controller::about_page(std::vector<Item>& items) {
    items.push_back(make(Item::Kind::heading, L"h.about", L"Monilux " MONILUX_VERSION_W));
    items.push_back(make(Item::Kind::note, L"about", tr("about_text")));
    items.push_back(make(Item::Kind::note, L"license", tr("license")));
    items.push_back(make(Item::Kind::note, L"privacy", tr("privacy")));
    Item welcome = make(Item::Kind::action, L"about.welcome", tr("welcome_again"));
    welcome.button = tr("show");
    welcome.quiet = true;
    welcome.clicked = [this] { show_welcome(); };
    items.push_back(welcome);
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
    run_schedule();
}

// Without a location there is no sun: the automation goes off with it.
void Controller::remove_location() {
    for (const char* key : {"latitude", "longitude", "place"}) settings_.set("sun", key, "");
    if (schedule_mode() == "sun") settings_.set("schedule", "mode", "off");
    settings_.set("sun", "enabled", "0");
    save_settings(settings_);
    search_status_.clear();
    run_schedule();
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
