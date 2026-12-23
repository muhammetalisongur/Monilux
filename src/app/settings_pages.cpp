// What the settings window shows and what its rows change.
#include "app/controller.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cwchar>

#include "app/key_names.h"
#include "app/language.h"
#include "core/schedule.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr wchar_t kDefaultServer[] = L"nominatim.openstreetmap.org";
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
    return {tr("page_general"), tr("page_monitors"), tr("page_sun"), tr("page_keys"), tr("page_about")};
}

std::vector<Item> Controller::page_items(int page) {
    std::vector<Item> items;
    switch (page) {
    case 0: general_page(items); break;
    case 1: monitors_page(items); break;
    case 2: sun_page(items); break;
    case 3: keys_page(items); break;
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
    Item knob = toggle(L"tray.knob", "knob", "tray", "knob", true, [this] { update_icon(); });
    knob.enabled = style == TrayStyle::monilux;
    items.push_back(knob);
    items.push_back(toggle(L"tray.animate", "animate", "tray", "animate", false));
}

void Controller::monitors_page(std::vector<Item>& items) {
    if (state_.monitors.empty()) items.push_back(make(Item::Kind::note, L"none", tr("no_monitors")));
    for (const auto& monitor : state_.monitors) {
        const std::wstring id = monitor.id;
        items.push_back(make(Item::Kind::heading, (L"h." + id).c_str(), monitor.label));
        Item level = make(Item::Kind::slider, (L"level." + id).c_str(), tr("brightness"));
        level.level = monitor.percent;
        level.changed = [this, id](int percent) {
            for (auto& m : state_.monitors) {
                if (m.id != id) continue;
                gate_.changed();
                m.percent = percent;
                if (m.internal) {
                    state_.panel = percent;
                    panel_written_at_ = GetTickCount64();
                }
                monitors_.set_brightness(m.id, m.internal, percent);
                update_icon();
                flyout_.update(rows(), linked_);
            }
        };
        items.push_back(level);
        if (monitor.internal) continue;
        const std::string section = monitor_section(id);
        Item power = make(Item::Kind::toggle, (L"power." + id).c_str(), tr("power_lock"));
        power.detail = tr("power_lock_detail");
        power.on = settings_.get_int(section, "power", 0) != 0;
        power.toggled = [this, section](bool on) { store(section, "power", on ? "1" : "0"); };
        items.push_back(power);
    }
}

void Controller::sun_page(std::vector<Item>& items) {
    const auto at = position();
    Item enable = toggle(L"sun.enabled", "sun_enable", "sun", "enabled", false, [this] {
        store("sun", "applied", "0");  // apply the current period at once
        run_schedule();
    });
    enable.enabled = at.has_value();
    enable.detail = tr(at ? "sun_enable_detail" : "needs_location");
    items.push_back(enable);

    items.push_back(make(Item::Kind::heading, L"h.location", tr("location")));
    Item windows = make(Item::Kind::action, L"location.windows", tr("location"));
    windows.detail = at ? degrees(settings_.get("sun", "latitude")) + L", " + degrees(settings_.get("sun", "longitude")) +
                              (settings_.get("sun", "place").empty() ? L"" : L"  " + widen(settings_.get("sun", "place")))
                        : tr("location_none");
    windows.button = tr("use_windows");
    windows.clicked = [this] { request_location(); };
    items.push_back(windows);

    Item search = make(Item::Kind::field, L"location.search", tr("search"));
    search.value = search_text_;
    search.options = {tr("search_hint")};
    search.button = tr("search_button");
    search.submitted = [this](const std::wstring& query) { this->search(query); };
    items.push_back(search);
    if (!search_status_.empty()) items.push_back(make(Item::Kind::note, L"search.status", tr(search_status_.c_str())));
    for (std::size_t i = 0; i < places_.size(); ++i) {
        Item result = make(Item::Kind::result, (L"place." + std::to_wstring(i)).c_str(), places_[i].name);
        result.clicked = [this, place = places_[i]] {
            settings_.set("sun", "latitude", std::to_string(place.latitude));
            settings_.set("sun", "longitude", std::to_string(place.longitude));
            settings_.set("sun", "place", narrow(place.name.substr(0, place.name.find(L','))));
            save_settings(settings_);
            places_.clear();
            search_status_ = "location_saved";
            run_schedule();
        };
        items.push_back(result);
    }
    items.push_back(make(Item::Kind::note, L"search.privacy", tr("search_privacy")));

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

    items.push_back(make(Item::Kind::heading, L"h.levels", tr("levels")));
    Item target = make(Item::Kind::choice, L"levels.target", tr("levels_for"));
    target.options.push_back(tr("all_monitors"));
    for (const auto& monitor : state_.monitors) target.options.push_back(monitor.label);
    if (levels_target_ > static_cast<int>(state_.monitors.size())) levels_target_ = 0;
    target.selected = levels_target_;
    target.changed = [this](int index) { levels_target_ = index; };
    items.push_back(target);

    const std::string section = levels_target_ ? monitor_section(state_.monitors[levels_target_ - 1].id) : "sun";
    for (int p = 0; p < kPeriods; ++p) {
        const auto period = static_cast<Period>(p);
        Item level = make(Item::Kind::slider, (L"period." + std::to_wstring(levels_target_) + L"." + std::to_wstring(p)).c_str(),
                          tr(kPeriodLabels[p]));
        const int common = settings_.get_int("sun", period_key(period), default_level(period));
        level.level = settings_.get_int(section, period_key(period), common);
        level.changed = [this, section, period](int value) { store(section, period_key(period), std::to_string(value)); };
        items.push_back(level);
    }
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
}

void Controller::search(const std::wstring& query) {
    // One request at a time, on request only: the server's usage policy.
    if (search_busy_ || query.empty()) return;
    search_busy_ = true;
    search_text_ = query;
    search_status_ = "searching";
    places_.clear();
    std::wstring server = widen(settings_.get("location", "search_server"));
    if (server.empty()) server = kDefaultServer;
    searching_ = std::jthread([window = window_, server, query, language = widen(current_language())] {
        const ULONGLONG started = GetTickCount64();
        auto result = std::make_unique<SearchResult>(search_places(server, query, language));
        const ULONGLONG spent = GetTickCount64() - started;
        if (spent < 1000) Sleep(static_cast<DWORD>(1000 - spent));  // at most one request per second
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
