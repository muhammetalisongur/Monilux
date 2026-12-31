// Comfort: focus mode, which keeps only the screen in use bright, and the break reminder.
#include "app/controller.h"

#include <algorithm>

#include "app/language.h"
#include "platform/displays.h"
#include "platform/programs.h"
#include "platform/system.h"

namespace monilux {
namespace {

// Sounds that every Windows has, all about as loud as its own notification sound.
struct Sound {
    const char* key;    // in the settings
    const char* label;
    const char* file;   // empty: the sound of the notice itself
};
constexpr Sound kSounds[] = {{"off", "state_off", ""},
                             {"", "break_sound_windows", ""},
                             {"calendar", "break_sound_calendar", "Windows Notify Calendar"},
                             {"email", "break_sound_email", "Windows Notify Email"},
                             {"message", "break_sound_message", "Windows Notify Messaging"},
                             {"alert", "break_sound_alert", "Windows Proximity Notification"}};
constexpr int kWindowsSound = 1;

int sound_of(const Settings& settings) {
    const auto found = std::ranges::find(kSounds, settings.get("break", "sound"), [](const Sound& one) { return std::string(one.key); });
    return found == std::end(kSounds) ? kWindowsSound : static_cast<int>(found - std::begin(kSounds));
}

constexpr std::uint64_t kRestedMs = 5 * 60'000;  // away that long counts as a break

// The monitor id behind the screen a window is mostly on.
std::wstring monitor_of(HWND window) {
    const auto ids = monitors_of(window);
    return ids.empty() ? std::wstring() : ids.front();
}

}  // namespace

void Controller::set_focus_mode(bool on) {
    if (on == focus_ || locked_) return;
    if (on) {
        focus_after_present_ = false;
        set_presenting(false);  // the opposite of it
    }
    focus_ = on;
    watch_programs();
    if (on) {
        active_profile_ = 0;
        cancel_ramp();
        focus_on(monitor_of(GetForegroundWindow()));
    } else {
        focus_on({});
        focused_.clear();
        run_schedule();  // a change that fell due meanwhile
    }
    flyout_.update(rows(), linked());
    settings_window_.refresh();
}

void Controller::follow_focus(HWND window) {
    // The taskbar is only on the way to another window.
    wchar_t name[32]{};
    GetClassNameW(window, name, 32);
    if (lstrcmpW(name, L"Shell_TrayWnd") == 0 || lstrcmpW(name, L"Shell_SecondaryTrayWnd") == 0) return;
    const auto pointed = is_desktop(window) ? monitors_of_pointed_desktop() : std::vector{monitor_of(window)};
    const std::wstring id = pointed.empty() ? std::wstring() : pointed.front();
    if (!id.empty() && id != focused_) focus_on(id);
}

// Every other screen goes down to the focus level; an empty id brings all of them back.
void Controller::focus_on(const std::wstring& id) {
    const int low = std::clamp(settings_.get_int("focus", "level", 20), 0, 100);
    gate_.changed();
    focused_ = id;
    for (MonitorState& monitor : state_.monitors) {
        const auto kept = std::find_if(before_focus_.begin(), before_focus_.end(),
                                       [&](const auto& entry) { return entry.first == monitor.id; });
        if (id.empty() || monitor.id == id) {
            if (kept == before_focus_.end()) continue;
            monitor.percent = kept->second;
            before_focus_.erase(kept);
            write(monitor);
        } else if (kept == before_focus_.end() && monitor.percent > low) {
            before_focus_.emplace_back(monitor.id, monitor.percent);
            monitor.percent = low;
            write(monitor);
        }
    }
    update_icon();
}

// The dimmed ones follow the slider, up to where they were before.
void Controller::apply_focus_level() {
    if (!focus_) return;
    const int low = std::clamp(settings_.get_int("focus", "level", 20), 0, 100);
    gate_.changed();
    for (MonitorState& monitor : state_.monitors) {
        for (const auto& [id, before] : before_focus_) {
            const int wanted = std::min(before, low);
            if (id != monitor.id || monitor.percent == wanted) continue;
            monitor.percent = wanted;
            write(monitor);
        }
    }
    focus_on(focused_);  // and one that was dark enough until now
    flyout_.update(rows(), linked());
}

// One timer for the whole stretch of work: nothing is measured in between.
void Controller::arm_break() {
    KillTimer(window_, kBreakTimer);
    if (!settings_.get_int("break", "enabled", 0)) return;
    const int minutes = std::clamp(settings_.get_int("break", "minutes", 20), 1, 240);
    SetCoalescableTimer(window_, kBreakTimer, minutes * 60'000u, nullptr, 5000);
}

void Controller::on_break_timer() {
    // Somebody who has been away has had their break; a full screen is not interrupted.
    if (!locked_ && !presenting_ && idle_milliseconds() < kRestedMs && !full_screen_in_front()) {
        update_notice_ = theme_notice_ = false;
        // The notice brings the sound of Windows itself, also in place of one that is missing.
        const int sound = sound_of(settings_);
        const bool played = sound > kWindowsSound && play_sound(kSounds[sound].file);
        tray_.notify(tr("break_text"), played || !sound);
    }
    arm_break();
}

void Controller::break_sound_rows(std::vector<Item>& items) {
    Item choice;
    choice.id = L"break.sound";
    choice.kind = Item::Kind::choice;
    choice.joined = true;
    choice.label = tr("break_sound");
    for (const Sound& sound : kSounds) choice.options.push_back(tr(sound.label));
    choice.selected = sound_of(settings_);
    choice.stays = true;  // to hear one after another
    choice.changed = [this](int chosen) {
        const Sound& sound = kSounds[std::clamp(chosen, 0, static_cast<int>(std::size(kSounds)) - 1)];
        store("break", "sound", sound.key);
        if (chosen > 0) play_sound(sound.file);
    };
    items.push_back(choice);
    if (!choice.selected) return;
    Item listen;
    listen.id = L"break.listen";
    listen.kind = Item::Kind::action;
    listen.joined = true;
    listen.label = tr("break_sound_listen");
    listen.button = tr("break_sound_play");
    listen.quiet = true;
    listen.clicked = [sound = choice.selected] { play_sound(kSounds[sound].file); };
    items.push_back(listen);
}

void Controller::comfort_rows(std::vector<Item>& items) {
    Item heading;
    heading.id = L"h.comfort";
    heading.kind = Item::Kind::heading;
    heading.label = tr("comfort");
    items.push_back(heading);

    awake_rows(items);
    idle_rows(items);
    if (focus_possible()) {
        Item focus;
        focus.id = L"focus.on";
        focus.kind = Item::Kind::toggle;
        focus.icon = L'\uE7B3';
        focus.label = tr("focus_mode");
        focus.detail = tr("focus_detail");
        focus.on = focus_;
        focus.toggled = [this](bool on) { set_focus_mode(on); };
        items.push_back(focus);

        if (focus.on) {
            Item level;
            level.id = L"focus.level";
            level.kind = Item::Kind::slider;
            level.joined = true;
            level.label = tr("focus_level");
            level.level = settings_.get_int("focus", "level", 20);
            level.changed = [this](int value) {
                store("focus", "level", std::to_string(value));
                apply_focus_level();
            };
            items.push_back(level);
        }
    }

    present_rows(items);

    Item reminder = toggle(L"break.enabled", "break_reminder", "break", "enabled", false, [this] { arm_break(); });
    reminder.detail = tr("break_detail");
    reminder.icon = L'\uEC32';
    items.push_back(reminder);
    if (!reminder.on) return;
    Item minutes;
    minutes.id = L"break.minutes";
    minutes.kind = Item::Kind::field;
    minutes.joined = true;
    minutes.label = tr("break_every");
    minutes.field_kind = FieldKind::number;
    minutes.value = std::to_wstring(settings_.get_int("break", "minutes", 20));
    minutes.submitted = [this, shown = minutes.value](const std::wstring& text) {
        if (text == shown) return;
        store("break", "minutes", std::to_string(std::clamp(std::wcstol(text.c_str(), nullptr, 10), 1L, 240L)));
        arm_break();
        settings_window_.refresh();
    };
    items.push_back(minutes);
    break_sound_rows(items);
}

}  // namespace monilux
