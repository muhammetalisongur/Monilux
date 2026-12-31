// Day and night: night light, light or dark colours, and their page.
#include "app/controller.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <iterator>
#include <string_view>
#include <utility>

#include "app/language.h"
#include "core/clock_schedule.h"
#include "core/looks.h"
#include "platform/appearance.h"
#include "platform/light_sensor.h"
#include "platform/programs.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr std::int64_t kLater = 6 * 3600;  // seconds: nothing to look at before

std::int64_t unix_now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

Item make(Item::Kind kind, const wchar_t* id, std::wstring label = {}) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

}  // namespace

// Night or day by the sun where there is a place, else by the clock, with the wait until that may change.
std::optional<DayNight> Controller::day_night(const std::string& section) const {
    if (!position()) {
        const int day = day_time(section, "day"), night = day_time(section, "night");
        if (day == night) return std::nullopt;
        std::vector<int> times;
        add_time(times, day);
        add_time(times, night);
        SYSTEMTIME local;
        GetLocalTime(&local);
        const auto state = clock_state(times, local.wHour * 3600 + local.wMinute * 60 + local.wSecond);
        return DayNight{state->minute == night, state->wait_seconds, true};
    }
    const auto sun = current_sun();
    if (!sun) return std::nullopt;
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    // There are more than two parts of a day: only from two of them it turns.
    const bool turns = sun->next && (sun->period == Period::solar_noon || sun->period == Period::night);
    return DayNight{sun->dark(), sun->next ? *sun->next - now + 2 : kLater, turns};
}

// Changes things only when day turns to night or back (or a choice was just made), so a
// manual change stays until then. Returns the seconds until it wants to look again.
std::int64_t Controller::apply_appearance() {
    const auto nights = day_night("daynight"), themes = day_night("theme");
    sync_warmth();
    if (nights && !locked_) {
        const std::string phase = nights->night ? "night" : "day";
        if (night_skip().over(unix_now(), nights->night, settings_.get("night", "applied") == "night")) skip_night(false);
        if (night_follows() && settings_.get("night", "applied") != phase) {
            if (switch_night(nights->night && !night_skipped())) store("night", "applied", phase);
        }
    }
    const std::int64_t again = apply_theme(themes);
    apply_looks();
    return std::min({nights ? nights->wait : kLater, themes ? themes->wait : kLater, again});
}

std::int64_t Controller::apply_theme(const std::optional<DayNight>& phase) {
    if (locked_ || !has(Feature::theme)) return kLater;
    const std::string mode = settings_.get("theme", "mode", "leave");
    const bool automatic = mode == "auto";
    std::optional<bool> light;
    if (mode == "light") light = true;
    else if (mode == "dark") light = false;
    else if (automatic && phase) light = !phase->night;
    if (!light) return kLater;
    const bool saving = automatic && on_battery() && settings_.get_int("theme", "battery", 0) != 0;
    if (saving) light = false;
    const std::int64_t notice = automatic && !saving ? theme_notice(*phase) : kLater;
    const std::string wanted = *light ? "light" : "dark";
    if (settings_.get("theme", "applied") == wanted) return notice;
    if (automatic && settings_.get("theme", "skip") == wanted) {  // left out, once
        settings_.set("theme", "skip", "");
        store("theme", "applied", wanted);
        settings_window_.refresh();
        return notice;
    }
    if (automatic && light_theme() != *light) {
        ThemeChange change;
        change.now = unix_now();
        change.postponed = theme_postponed_;
        change.by_hand = theme_at_once_;
        change.playing = settings_.get_int("theme", "games", 1) != 0 && game_of(GetForegroundWindow());
        change.wanted_unused = std::clamp(settings_.get_int("theme", "unused", 0), 0, 60) * 60;
        change.unused = static_cast<std::int64_t>(idle_milliseconds() / 1000);
        if (const std::int64_t wait = theme_wait(change); wait > 0) return std::min(wait, notice);
    }
    show_theme(*light);
    store("theme", "applied", wanted);
    return notice;
}

std::int64_t Controller::theme_notice(const DayNight& phase) {
    const int minutes = std::clamp(settings_.get_int("theme", "notice", 0), 0, 60);
    // Nothing will change when it was left out, or already looks that way.
    if (!minutes || !phase.turns || !settings_.get("theme", "skip").empty() || light_theme() == phase.night) return kLater;
    if (phase.wait > minutes * 60) return phase.wait - minutes * 60;
    const std::int64_t change = unix_now() + phase.wait;
    if (std::abs(change - theme_noticed_) > 60) {
        theme_noticed_ = theme_change_ = change;
        update_notice_ = false;
        theme_notice_ = true;
        const int left = std::max(1, static_cast<int>((phase.wait + 30) / 60));
        tray_.notify(tr(phase.night ? "soon_light" : "soon_dark") + L": " + duration_text(left) + L"\n" + tr("soon_postpone"));
    }
    return kLater;
}

// By a click on the notice: an hour later than it would have been.
void Controller::postpone_theme() {
    theme_postponed_ = theme_change_ + 3600;
    run_schedule();
    settings_window_.refresh();
}

bool Controller::light_bar(bool light) const {
    const std::string own = settings_.get("theme", "taskbar");
    return own == "light" || (own != "dark" && light);
}

// Colours and, only if the user chose so, what goes with them.
void Controller::show_theme(bool light) {
    set_light_theme(light, light_bar(light));
    update_icon();
    flyout_.theme_changed();
    apply_looks();
}

void Controller::toggle_theme() { show_theme(!light_theme()); }

bool Controller::night_follows() const { return has(Feature::night_light) && settings_.get_int("night", "follow", 0) != 0; }

// By the button of the panel. By night it counts until the morning, then the times go on as they are.
void Controller::toggle_night() {
    const bool on = night_on().value_or(false);
    if (!switch_night(!on)) return;
    night_button_ = true;
    const auto now = day_night("daynight");
    if (night_follows() && now && now->night) skip_night(on);
    flyout_.update(rows(), linked());
    settings_window_.refresh();
}

NightSkip Controller::night_skip() const { return {std::atoll(settings_.get("night", "skip").c_str())}; }

bool Controller::night_skipped() const { return night_skip().in_force(unix_now()); }

void Controller::skip_night(bool skip) { store("night", "skip", skip ? std::to_string(unix_now()) : "0"); }

void Controller::skip_tonight() {
    skip_night(!night_skipped());
    // By day it is about the coming night: the light stays as it is.
    if (const auto now = day_night("daynight"); now && now->night) store("night", "applied", "");
    run_schedule();
    settings_window_.refresh();
}

// Forgets what was applied, so that a new choice takes effect at once.
void Controller::appearance_again() {
    settings_.set("night", "applied", "");
    store("theme", "applied", "");
    theme_at_once_ = true;
    // Asked for by hand: not even a full screen makes it wait.
    if (!dimmed_ && !held_ && !focus_ && !presenting_) apply_appearance();
    run_schedule();
    theme_at_once_ = false;
}

// Hours and minutes are chosen one after the other, so the same time can come up on the way:
// it is shown, but the one before stays in force until the two differ.
void Controller::set_day_time(const std::string& section, const std::string& key, int minute) {
    const std::string other = key == "day" ? "night" : "day";
    const auto refused = times_refused_.find(section + other);
    const int against = refused != times_refused_.end() ? refused->second : day_time(section, other);
    if (minute == against) {
        times_refused_[section + key] = minute;
        return;
    }
    if (refused != times_refused_.end()) store(section, other, format_time(refused->second));
    store(section, key, format_time(minute));
    times_refused_.erase(section + "day");
    times_refused_.erase(section + "night");
}

// The theme had the times of the night light once: they count until it gets its own.
int Controller::day_time(const std::string& section, const std::string& key) const {
    const auto shared = parse_time(settings_.get("daynight", key));
    const auto own = section == "daynight" ? shared : parse_time(settings_.get(section, key));
    return own ? *own : shared.value_or(key == "day" ? 7 * 60 : 19 * 60);
}

// Without a place the night light and the theme need to be told when day and night begin.
void Controller::day_time_rows(std::vector<Item>& items, const std::string& section) {
    if (position()) return;
    const auto time = [&](const char* label, const std::string& key) {
        Item picker = make(Item::Kind::time, widen(section + "." + key).c_str(), tr(label));
        picker.joined = true;
        const auto refused = times_refused_.find(section + key);
        picker.selected = refused != times_refused_.end() ? refused->second : day_time(section, key);
        picker.value = clock_text(picker.selected);
        picker.changed = [this, section, key](int minute) {
            set_day_time(section, key, minute);
            appearance_again();
        };
        items.push_back(picker);
    };
    time("day_from", "day");
    time("night_from", "night");
    const bool refused = times_refused_.contains(section + "day") || times_refused_.contains(section + "night");
    if (!refused && day_night(section)) return;
    Item same = make(Item::Kind::note, widen(section + ".same").c_str(), tr(refused ? "times_differ" : "same_times"));
    same.joined = true;
    items.push_back(same);
}

// The place on top, then what can follow the sun there.
void Controller::day_page(std::vector<Item>& items) {
    const auto heading = [&](const wchar_t* id, const char* label) { items.push_back(make(Item::Kind::heading, id, tr(label))); };
    const bool sensor = has(Feature::light_sensor) && has_light_sensor(), nights = has(Feature::night_light), themes = has(Feature::theme);
    if (has(Feature::schedule) || nights || themes) location_rows(items);
    if (has(Feature::schedule) || sensor) {
        heading(L"h.brightness", "brightness");
        schedule_rows(items);
    }
    if (nights) {
        heading(L"h.night", "night_light");
        night_rows(items);
    }
    if (!themes) return;
    heading(L"h.theme", "theme");
    theme_rows(items);
    if (has(Feature::wallpaper)) wallpaper_rows(items);
    looks_rows(items);
}

void Controller::theme_rows(std::vector<Item>& items) {
    const auto again = [this] { appearance_again(); };
    constexpr const char* themes[] = {"leave", "auto", "light", "dark"};
    Item theme = make(Item::Kind::choice, L"theme.mode", tr("toggle_theme"));
    theme.icon = L'\uE790';
    theme.options = {tr("state_off"), tr("theme_auto"), tr("tab_light"), tr("tab_dark")};
    const std::string mode = settings_.get("theme", "mode", "leave");
    if (mode == "leave") theme.detail = tr("theme_off");
    if (mode == "auto") theme.detail = tr(position() ? "theme_auto_sun" : "theme_auto_clock");
    if (mode == "light") theme.detail = tr("theme_light_detail");
    if (mode == "dark") theme.detail = tr("theme_dark_detail");
    for (int i = 0; i < 4; ++i) {
        if (mode == themes[i]) theme.selected = i;
    }
    theme.changed = [this, again](int index) {
        constexpr const char* names[] = {"leave", "auto", "light", "dark"};
        const bool was_off = settings_.get("theme", "mode", "leave") == "leave";
        if (index && was_off && has(Feature::wallpaper) && settings_.get("wallpaper", "mode", "leave") != "leave") keep_wallpaper();
        store("theme", "mode", names[index]);
        again();
    };
    items.push_back(theme);
    if (mode == "auto") day_time_rows(items, "theme");
    if (mode == "leave") return;
    Item bar = make(Item::Kind::choice, L"theme.taskbar", tr("theme_taskbar"));
    bar.detail = tr("theme_taskbar_detail");
    bar.joined = true;
    bar.options = {tr("taskbar_follow"), tr("taskbar_light"), tr("taskbar_dark")};
    const std::string own = settings_.get("theme", "taskbar");
    bar.selected = own == "light" ? 1 : own == "dark" ? 2 : 0;
    bar.changed = [this](int index) {
        constexpr const char* names[] = {"", "light", "dark"};
        store("theme", "taskbar", names[index]);
        show_theme(light_theme());
    };
    items.push_back(bar);
    if (mode == "auto") theme_conditions(items);
}

// When an automatic change may happen, folded away under the times.
void Controller::theme_conditions(std::vector<Item>& items) {
    const std::size_t from = items.size();
    const auto phase = day_night("theme");
    const auto minutes = [&](const wchar_t* id, const char* label, const char* key, std::vector<int> offered) {
        Item item = make(Item::Kind::choice, id, tr(label));
        const int chosen = settings_.get_int("theme", key, 0);
        for (std::size_t i = 0; i < offered.size(); ++i) {
            item.options.push_back(offered[i] ? duration_text(offered[i]) : tr("state_off"));
            if (offered[i] == chosen) item.selected = static_cast<int>(i);
        }
        item.changed = [this, key = std::string(key), offered](int index) {
            store("theme", key, std::to_string(offered[index]));
            run_schedule();
        };
        return item;
    };
    Item skip = make(Item::Kind::toggle, L"theme.skip", tr("skip_change"));
    skip.detail = tr("skip_change_detail");
    skip.on = !settings_.get("theme", "skip").empty();
    if (theme_postponed_ > unix_now()) {
        const std::time_t until = theme_postponed_;
        std::tm local{};
        localtime_s(&local, &until);
        skip.detail = tr("postponed_until") + L" " + clock_text(local.tm_hour * 60 + local.tm_min);
    }
    skip.toggled = [this, night = phase && phase->night](bool on) {
        store("theme", "skip", !on ? "" : night ? "light" : "dark");
        run_schedule();
    };
    if (phase) items.push_back(skip);
    if (section(items, L"fold.theme.conditions", tr("conditions"), tr("conditions_detail"))) {
        Item notice = minutes(L"theme.notice", "change_notice", "notice", {0, 1, 5, 10, 15, 30});
        notice.detail = tr("change_notice_detail");
        items.push_back(notice);
        const auto look = [this] { run_schedule(); };
        Item games = toggle(L"theme.games", "games_wait", "theme", "games", true, look);
        games.detail = tr("games_wait_detail");
        items.push_back(games);
        Item unused = minutes(L"theme.unused", "unused_wait", "unused", {0, 1, 3, 5, 10, 15, 30});
        unused.detail = tr("unused_detail");
        items.push_back(unused);
        if (has_battery()) {
            Item battery = toggle(L"theme.battery", "battery_dark", "theme", "battery", false, look);
            battery.detail = tr("battery_dark_detail");
            items.push_back(battery);
        }
    }
    join(items, from);
}

void Controller::night_rows(std::vector<Item>& items) {
    const auto again = [this] { appearance_again(); };
    if (!night_possible()) {
        // only by Windows itself
    } else if (!night_on()) {
        items.push_back(make(Item::Kind::note, L"night.unknown", tr("night_unknown")));
    } else {
        Item now = make(Item::Kind::toggle, L"night.now", tr("night_light"));
        now.icon = L'\uE708';
        now.detail = tr("night_now_detail");
        now.on = *night_on();
        now.toggled = [this](bool) { toggle_night(); };
        items.push_back(now);
        Item follow = make(Item::Kind::toggle, L"night.follow", tr("night_auto"));
        follow.joined = true;
        follow.detail = tr(position() ? "night_follow_sun" : "night_light_follow");
        follow.on = night_follows();
        follow.toggled = [this, again](bool on) {
            store("night", "follow", on ? "1" : "0");
            skip_night(false);
            again();  // turned off, the light stays as it is: the switch above is for that
        };
        items.push_back(follow);
        if (follow.on) {
            Item skip = make(Item::Kind::toggle, L"night.skip", tr("not_tonight"));
            skip.detail = tr("not_tonight_detail");
            skip.joined = true;
            skip.on = night_skipped();
            skip.toggled = [this](bool) { skip_tonight(); };
            items.push_back(skip);
            day_time_rows(items, "daynight");
        }
    }

    warmth_rows(items, night_on().has_value(), night_follows() || night_on().value_or(false));
}

}  // namespace monilux
