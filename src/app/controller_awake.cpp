// Keeping the screens on: for a while or for good, and under a full-screen application.
#include "app/controller.h"

#include <algorithm>
#include <chrono>

#include "app/language.h"
#include "core/awake.h"
#include "core/event_log.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr std::int64_t kLongestWait = 3600;  // seconds; the clock may be changed meanwhile

std::int64_t unix_now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::wstring clock_of(std::int64_t when) {
    const std::time_t time = when;
    std::tm local{};
    return localtime_s(&local, &time) == 0 ? clock_text(local.tm_hour * 60 + local.tm_min) : L"";
}

}  // namespace

// Holds or lets go of the screens as the settings, the clock and the lock ask for.
void Controller::update_awake() {
    KillTimer(window_, kAwakeTimer);
    const std::int64_t now = unix_now();
    const Awake wanted = has(Feature::awake) ? awake_state(settings_, now) : Awake{};
    if (has(Feature::awake) && wanted.mode == AwakeMode::off && !settings_.get("awake", "mode").empty()) {
        set_awake(settings_, AwakeMode::off, now);  // its time is up
        save_settings(settings_);
    }
    if (wanted.mode == AwakeMode::timed) {
        SetTimer(window_, kAwakeTimer, static_cast<UINT>(std::min(wanted.until - now, kLongestWait) * 1000 + 500), nullptr);
    }
    const bool hold = wanted.mode != AwakeMode::off && !locked_;  // the lock screen may go dark
    if (hold != awake_) {
        awake_ = hold;
        keep_display_on(hold);
        log_event(hold ? "screens kept on" : "screens may turn off");
        if (hold) end_idle();
        else arm_idle();
    }
    watch_full_screen();
    settings_window_.refresh();
}

void Controller::choose_awake(AwakeMode mode, int minutes) {
    if (minutes) settings_.set("awake", "minutes", std::to_string(minutes));
    set_awake(settings_, mode, unix_now());
    save_settings(settings_);
    update_awake();
}

// Windows says how long it waits and whether the screens are on; one timer looks shortly before
// they would go dark. Nothing is asked in between.
void Controller::watch_full_screen() {
    const bool wanted = has(Feature::awake) && settings_.get_int("awake", "fullscreen", 0) != 0;
    watch_display_power(wanted, window_);  // tells what is true now, too
    if (!wanted) {
        screen_timeout_ = 0;
        KillTimer(window_, kFullScreenTimer);
    }
}

void Controller::on_display_power(LPARAM lparam) {
    const DisplayPower news = read_display_power(lparam);
    if (news.timeout) screen_timeout_ = *news.timeout;
    if (news.on) screens_on_ = *news.on;
    if (news.timeout || news.on) arm_full_screen();
}

void Controller::arm_full_screen() {
    KillTimer(window_, kFullScreenTimer);
    if (!screen_timeout_ || !screens_on_) return;  // never, or already dark: that is not undone
    const auto quiet = std::min<std::uint64_t>(idle_milliseconds(), GetTickCount64() - kept_on_at_);
    const std::uint32_t wait = before_screen_off(screen_timeout_, quiet);
    // At that moment already: this time has been looked after, the next one is a whole stretch away.
    SetTimer(window_, kFullScreenTimer, wait ? wait + 50 : before_screen_off(screen_timeout_, 0), nullptr);
}

void Controller::on_full_screen_timer() {
    const auto quiet = std::min<std::uint64_t>(idle_milliseconds(), GetTickCount64() - kept_on_at_);
    if (!before_screen_off(screen_timeout_, quiet) && !awake_ && !locked_ && !dimmed_ && full_screen_in_front()) {
        keep_display_on_once();
        kept_on_at_ = GetTickCount64();
        log_event("screens kept on for a full-screen application");
    }
    arm_full_screen();
}

// The menu's items, checked where it stands; 0 minutes is for good.
void Controller::awake_menu(HMENU menu, UINT first_command) {
    const Awake now = awake_state(settings_, unix_now());
    HMENU sub = CreatePopupMenu();
    if (!sub) return;
    AppendMenuW(sub, MF_STRING | (now.mode == AwakeMode::off ? MF_CHECKED : 0u), first_command, tr("state_off").c_str());
    UINT command = first_command;
    for (const int minutes : kAwakeMinutes) {
        const bool on = now.mode == AwakeMode::timed && awake_minutes(settings_) == minutes;
        AppendMenuW(sub, MF_STRING | (on ? MF_CHECKED : 0u), ++command, duration_text(minutes).c_str());
    }
    AppendMenuW(sub, MF_STRING | (now.mode == AwakeMode::always ? MF_CHECKED : 0u), ++command, tr("awake_always").c_str());
    std::wstring label = tr("awake");
    if (now.mode == AwakeMode::timed) label += L"  (" + tr("awake_until") + L" " + clock_of(now.until) + L")";
    AppendMenuW(menu, MF_POPUP | (now.mode != AwakeMode::off ? MF_CHECKED : 0u), reinterpret_cast<UINT_PTR>(sub), label.c_str());
}

void Controller::on_awake_menu(UINT choice) {
    constexpr UINT kTimes = static_cast<UINT>(std::size(kAwakeMinutes));
    if (choice == 0) choose_awake(AwakeMode::off);
    else if (choice <= kTimes) choose_awake(AwakeMode::timed, kAwakeMinutes[choice - 1]);
    else choose_awake(AwakeMode::always);
}

void Controller::awake_rows(std::vector<Item>& items) {
    if (!has(Feature::awake)) return;
    const Awake now = awake_state(settings_, unix_now());
    Item mode;
    mode.kind = Item::Kind::choice;
    mode.id = L"awake.mode";
    mode.label = tr("awake");
    mode.detail = now.mode == AwakeMode::timed ? tr("awake_until") + L" " + clock_of(now.until) : tr("awake_detail");
    mode.icon = L'\uE7F4';
    mode.options = {tr("state_off"), tr("awake_timed"), tr("awake_always")};
    mode.selected = static_cast<int>(now.mode);
    mode.changed = [this](int index) { choose_awake(static_cast<AwakeMode>(std::clamp(index, 0, 2))); };
    items.push_back(mode);
    if (now.mode == AwakeMode::timed) {
        Item minutes;
        minutes.kind = Item::Kind::field;
        minutes.id = L"awake.minutes";
        minutes.joined = true;
        minutes.label = tr("awake_minutes");
        minutes.field_kind = FieldKind::number;
        minutes.value = std::to_wstring(awake_minutes(settings_));
        minutes.submitted = [this, shown = minutes.value](const std::wstring& text) {
            if (text == shown) return;
            choose_awake(AwakeMode::timed, static_cast<int>(std::clamp(std::wcstol(text.c_str(), nullptr, 10), 1L, 1440L)));
        };
        items.push_back(minutes);
    }
    Item full = toggle(L"awake.fullscreen", "awake_fullscreen", "awake", "fullscreen", false, [this] { watch_full_screen(); });
    full.detail = tr("awake_fullscreen_detail");
    full.joined = true;
    items.push_back(full);
}

}  // namespace monilux
