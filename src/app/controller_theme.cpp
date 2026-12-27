// Day and night: night light, light or dark colours, wallpaper, and their page.
#include "app/controller.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <string_view>
#include <utility>

#include "app/language.h"
#include "core/clock_schedule.h"
#include "platform/appearance.h"
#include "platform/system.h"

namespace monilux {
namespace {

Item make(Item::Kind kind, const wchar_t* id, std::wstring label = {}) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

std::wstring file_name(const std::wstring& path) { return path.substr(path.find_last_of(L"\\/") + 1); }

}  // namespace

// Night or day by the chosen source, with the wait until that may change.
std::optional<DayNight> Controller::day_night() const {
    if (settings_.get("daynight", "source", "sun") == "clock") {
        const auto day = parse_time(settings_.get("daynight", "day", "07:00"));
        const auto night = parse_time(settings_.get("daynight", "night", "19:00"));
        if (!day || !night || *day == *night) return std::nullopt;
        std::vector<int> times;
        add_time(times, *day);
        add_time(times, *night);
        SYSTEMTIME local;
        GetLocalTime(&local);
        const auto state = clock_state(times, local.wHour * 3600 + local.wMinute * 60 + local.wSecond);
        return DayNight{state->minute == *night, state->wait_seconds};
    }
    const auto sun = current_sun();
    if (!sun) return std::nullopt;
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    return DayNight{sun->dark(), sun->next ? *sun->next - now + 2 : 6 * 3600};
}

// Changes things only when day turns to night or back (or a choice was just made), so a
// manual change stays until then. Returns the seconds until it wants to look again.
std::int64_t Controller::apply_appearance() {
    const auto now = day_night();
    sync_warmth();
    if (!now) return apply_theme(std::nullopt), 6 * 3600;
    if (!locked_) {
        const std::string phase = now->night ? "night" : "day";
        if (!now->night && settings_.get_int("night", "skip", 0)) store("night", "skip", "0");
        if (night_follows() && settings_.get("night", "applied") != phase) {
            if (switch_night(now->night && !settings_.get_int("night", "skip", 0))) store("night", "applied", phase);
        }
    }
    apply_theme(now->night);
    return now->wait;
}

void Controller::apply_theme(std::optional<bool> night) {
    if (locked_ || !has(Feature::theme)) return;
    const std::string mode = settings_.get("theme", "mode", "leave");
    std::optional<bool> light;
    if (mode == "light") light = true;
    else if (mode == "dark") light = false;
    else if (mode == "auto" && night) light = !*night;
    if (!light) return;
    const std::string wanted = *light ? "light" : "dark";
    if (settings_.get("theme", "applied") == wanted) return;
    show_theme(*light);
    store("theme", "applied", wanted);
}

// Colours and, only if the user chose so, the wallpaper.
void Controller::show_theme(bool light) {
    set_light_theme(light);
    update_icon();
    flyout_.theme_changed();
    if (!has(Feature::wallpaper)) return;
    const std::string wallpaper = settings_.get("wallpaper", "mode", "leave");
    if (wallpaper == "windows") set_wallpaper(windows_wallpaper(light));
    else if (wallpaper == "own") set_wallpaper(widen(settings_.get("wallpaper", light ? "light" : "dark")));
    else if (wallpaper == "slides") {
        set_wallpaper_slides(widen(settings_.get("wallpaper", light ? "light_folder" : "dark_folder")),
                             std::clamp(settings_.get_int("wallpaper", "minutes", 30), 1, 1440), settings_.get_int("wallpaper", "shuffle", 1) != 0);
    }
}

void Controller::toggle_theme() { show_theme(!light_theme()); }

bool Controller::night_follows() const { return has(Feature::night_light) && settings_.get_int("night", "follow", 0) != 0; }

void Controller::skip_tonight() {
    const bool skip = settings_.get_int("night", "skip", 0) == 0;
    store("night", "skip", skip ? "1" : "0");
    store("night", "applied", "");
    run_schedule();
    settings_window_.refresh();
}

// Forgets what was applied, so that a new choice takes effect at once.
void Controller::appearance_again() {
    settings_.set("night", "applied", "");
    store("theme", "applied", "");
    run_schedule();
}

// When the night begins: asked only if the theme or night light follows it.
void Controller::day_night_rows(std::vector<Item>& items) {
    const auto again = [this] { appearance_again(); };
    const bool clock = settings_.get("daynight", "source", "sun") == "clock";
    Item source = make(Item::Kind::choice, L"daynight.source", tr("day_night"));
    source.icon = L'\uE793';
    source.options = {tr("mode_sun"), tr("mode_clock")};
    source.selected = clock ? 1 : 0;
    source.changed = [this, again](int index) {
        store("daynight", "source", index ? "clock" : "sun");
        again();
    };
    items.push_back(source);
    if (clock) {
        const auto time = [&](const wchar_t* id, const char* label, const char* key, const char* fallback) {
            Item picker = make(Item::Kind::time, id, tr(label));
            picker.joined = true;
            picker.selected = parse_time(settings_.get("daynight", key, fallback)).value_or(*parse_time(fallback));
            picker.value = clock_text(picker.selected);
            picker.changed = [this, again, key = std::string(key)](int minute) {
                store("daynight", key, format_time(minute));
                again();
            };
            items.push_back(picker);
        };
        time(L"daynight.day", "day_from", "day", "07:00");
        time(L"daynight.night", "night_from", "night", "19:00");
        if (!day_night()) {
            Item same = make(Item::Kind::note, L"daynight.same", tr("same_times"));
            same.joined = true;
            items.push_back(same);
        }
    } else {
        location_rows(items);
    }
}

void Controller::theme_page(std::vector<Item>& items) {
    const auto again = [this] { appearance_again(); };
    constexpr const char* themes[] = {"leave", "auto", "light", "dark"};
    Item theme = make(Item::Kind::choice, L"theme.mode", tr("theme"));
    theme.icon = L'\uE790';
    theme.options = {tr("leave"), tr("theme_auto"), tr("theme_light"), tr("theme_dark")};
    const std::string mode = settings_.get("theme", "mode", "leave");
    for (int i = 0; i < 4; ++i) {
        if (mode == themes[i]) theme.selected = i;
    }
    theme.changed = [this, again](int index) {
        constexpr const char* names[] = {"leave", "auto", "light", "dark"};
        store("theme", "mode", names[index]);
        again();
    };
    if (has(Feature::theme)) {
        items.push_back(theme);
        if (mode == "leave" && has(Feature::wallpaper)) items.push_back(make(Item::Kind::note, L"theme.first", tr("theme_first")));
        if (mode != "leave" && has(Feature::wallpaper)) wallpaper_rows(items);
    }

    if (!has(Feature::night_light) || !night_possible()) {
        // not asked for, or only by Windows itself
    } else if (!night_on()) {
        items.push_back(make(Item::Kind::note, L"night.unknown", tr("night_unknown")));
    } else {
        Item follow = make(Item::Kind::toggle, L"night.follow", tr("night_light"));
        follow.icon = L'\uE708';
        follow.detail = tr("night_light_follow");
        follow.on = night_follows();
        follow.toggled = [this, again](bool on) {
            store("night", "follow", on ? "1" : "0");
            store("night", "skip", "0");
            if (!on && warm_by_monitors()) switch_night(false);
            again();
        };
        items.push_back(follow);
        if (follow.on) {
            Item skip = make(Item::Kind::toggle, L"night.skip", tr("not_tonight"));
            skip.joined = true;
            skip.on = settings_.get_int("night", "skip", 0) != 0;
            skip.toggled = [this](bool) { skip_tonight(); };
            items.push_back(skip);
        }
    }

    if (has(Feature::night_light)) warmth_rows(items, night_on().has_value());

    if ((has(Feature::theme) && mode == "auto") || (night_follows() && night_possible())) day_night_rows(items);
}

void Controller::choose_wallpaper(bool light) {
    if (std::exchange(transferring_, true)) return;  // a dialog is open already
    const bool slides = settings_.get("wallpaper", "mode") == "slides";
    const HWND owner = settings_window_.handle();
    const std::wstring chosen = slides ? choose_folder(owner) : choose_picture(owner);
    transferring_ = false;
    if (chosen.empty()) return;
    store("wallpaper", std::string(light ? "light" : "dark") + (slides ? "_folder" : ""), narrow(chosen));
    appearance_again();
    settings_window_.refresh();
}

void Controller::wallpaper_rows(std::vector<Item>& items) {
    const auto again = [this] { appearance_again(); };
    const std::string wallpaper = settings_.get("wallpaper", "mode", "leave");
    Item choice = make(Item::Kind::choice, L"wallpaper.mode", tr("wallpaper"));
    choice.icon = L'\uE91B';
    choice.options = {tr("leave"), tr("wallpaper_windows"), tr("wallpaper_own"), tr("wallpaper_slides")};
    choice.selected = wallpaper == "windows" ? 1 : wallpaper == "own" ? 2 : wallpaper == "slides" ? 3 : 0;
    choice.changed = [this, again](int index) {
        constexpr const char* names[] = {"leave", "windows", "own", "slides"};
        store("wallpaper", "mode", names[index]);
        again();
    };
    items.push_back(choice);
    const bool slides = wallpaper == "slides";
    if (wallpaper != "own" && !slides) return;
    const auto picture = [&](const wchar_t* id, const char* label, const char* key) {
        Item item = make(Item::Kind::action, id, tr(label));
        const std::wstring path = widen(settings_.get("wallpaper", key));
        item.detail = path.empty() ? tr("none_chosen") : file_name(path);
        item.button = tr("choose");
        item.joined = true;
        // The dialog opens after this press has returned: a screen reader waits for that.
        item.clicked = [this, light = std::string_view(key).starts_with("light")] { PostMessageW(window_, kPictureMessage, light, 0); };
        items.push_back(item);
    };
    if (slides) {
        picture(L"wallpaper.light_folder", "folder_light", "light_folder");
        picture(L"wallpaper.dark_folder", "folder_dark", "dark_folder");
        static constexpr int kEvery[] = {1, 10, 30, 60, 360, 1440};
        Item every = make(Item::Kind::choice, L"wallpaper.every", tr("slide_every"));
        every.joined = true;
        for (int i = 0; i < static_cast<int>(std::size(kEvery)); ++i) {
            every.options.push_back(duration_text(kEvery[i]));
            if (settings_.get_int("wallpaper", "minutes", 30) == kEvery[i]) every.selected = i;
        }
        every.changed = [this, again](int index) {
            store("wallpaper", "minutes", std::to_string(kEvery[index]));
            again();
        };
        items.push_back(every);
        Item shuffle = toggle(L"wallpaper.shuffle", "slide_shuffle", "wallpaper", "shuffle", true, again);
        shuffle.joined = true;
        items.push_back(shuffle);
        return;
    }
    picture(L"wallpaper.light", "picture_light", "light");
    picture(L"wallpaper.dark", "picture_dark", "dark");
}

}  // namespace monilux
