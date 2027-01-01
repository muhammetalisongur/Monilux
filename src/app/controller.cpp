#include "core/percent.h"
#include "app/controller.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <utility>

#include "app/language.h"
#include "app/tray_wheel.h"
#include "core/event_log.h"
#include "core/flyout_layout.h"
#include "core/profiles.h"
#include "platform/sound.h"
#include "platform/appearance.h"
#include "platform/programs.h"
#include "platform/cleaning.h"
#include "platform/package.h"
#include "platform/system.h"
#include "../../res/resource.h"

namespace monilux {

namespace {

constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kSnapshotMessage = WM_APP + 2;
constexpr UINT kWheelMessage = WM_APP + 3;
constexpr UINT kCommandOpen = 1;
constexpr UINT kCommandExit = 2;
constexpr UINT kCommandSettings = 3;
constexpr UINT kCommandSkipNight = 4;
constexpr UINT kCommandFocus = 5;
constexpr UINT kCommandPresent = 6;
constexpr UINT kCommandClean = 7;
constexpr UINT kCommandRefresh = 8;
constexpr UINT kCommandHold = 80;      // plus the choice
constexpr UINT kCommandAwake = 50;     // plus the choice
constexpr UINT kCommandProfile = 100;  // plus the profile id
constexpr UINT_PTR kIconTimer = 1;
constexpr UINT kIconFrameMs = 35;
constexpr ULONGLONG kFreshMs = 3000;

}  // namespace

Controller::Controller(HINSTANCE instance, HWND window)
    : instance_(instance),
      window_(window),
      settings_(load_settings()),
      linked_(settings_.get_int("flyout", "linked", 0) != 0),
      monitors_(window, kSnapshotMessage),
      flyout_({
          [this] {
              FlyoutText text{tr("linked"), tr("each_monitor"),
                              tr("settings"), tr("toggle_theme"), tr("screens_off"), tr("pair_join"), tr("pair_next"),
                              tr("pair_split"), tr("undo_level"), hold_text(), rtl_language(), {}};
              if (has(Feature::panel_profiles)) {
                  for (const int id : saved_profiles()) {
                      text.profiles.push_back({profile_glyph(profile_icon(settings_, id)), profile_name(id), id == active_profile_});
                  }
              }
              text.none = tr("no_monitors");
              text.show_settings = has(Feature::panel_settings);
              text.show_link = has(Feature::panel_link) && shown_monitors() > 1;
              text.show_theme = has(Feature::panel_theme);
              text.show_screens_off = has(Feature::panel_screens_off);
              text.show_undo = can_undo();
              text.show_hold = has(Feature::panel_hold) && schedule_on();
              text.holding = paused_;
              text.hold_choice = hold_choice_;
              text.hold_title = paused_ ? hold_text() : tr("hold_ask");
              if (!newer_.empty()) text.update = tr("update_found") + L" " + widen(newer_);
              text.hold_options = hold_options();
              text.hold_options[0] = tr("resume");
              text.focus = tr("focus_mode");
              text.show_focus = has(Feature::panel_focus) && focus_possible();
              text.focusing = focus_;
              text.present = tr("present");
              text.show_present = has(Feature::panel_present);
              text.presenting = presenting_;
              text.sound = tr("sound_all");
              text.show_sound = has(Feature::panel_sound) && (sound_share_ || can_share_sound());
              text.sounding = sound_share_ != nullptr;
              if (has(Feature::panel_night)) {
                  const bool on = night_on().value_or(false);
                  text.show_night = night_on() && (on || night_follows() || night_button_);
                  text.night_on = on;
                  text.night = tr(on ? "night_turn_off" : "night_turn_on");
              }
              text.movable = has(Feature::panel_order);
              return text;
          },
          [this] { open_settings(); },
          [this] { toggle_theme(); },
          [this](const FlyoutRow& row, int percent) { level_from_user(row, percent); },
          [this] {
              linked_ = !linked_;
              settings_.set("flyout", "linked", linked_ ? "1" : "0");
              save_settings(settings_);
              flyout_.update(rows(), linked());
          },
          [this] {
              flyout_closed_at_ = GetTickCount64();
              night_button_ = false;
              pair_first_.clear();
              tray_.show_tip(true);
              monitors_.release_panel();
          },
          [this](int index) {
              const auto ids = saved_profiles();
              if (index >= static_cast<int>(ids.size())) return;
              choose_profile(ids[index]);
          },
          [this](const std::wstring& id) { expand_row(id); },
          [this] {
              flyout_.close();
              screens_off();
          },
          [this](const std::wstring& id) { pair_monitor(id); },
          [this] { undo_levels(); },
          [this](int choice) { hold_schedule(choice); },
          [this](const std::vector<std::wstring>& ids) { order_cards(ids); },
          [this](const std::wstring& id, int choice) { choose_in_card(id, choice); },
          [this] { set_focus_mode(!focus_); },
          [this] { set_presenting(!presenting_); },
          [this] {
              store("sound", "all", sound_share_ ? "0" : "1");
              sync_sound_share();
              read_details();
              flyout_.update(rows(), linked());
              settings_window_.refresh();
          },
          [this] { toggle_night(); },
      }),
      settings_window_({
          [this] { return pages(); },
          [this](int page) { return page_items(page); },
          [this] {
              return SettingsText{L"Monilux - " + tr("settings"), tr("key_press"), tr("numbers_only"), tr("key_reserved"),
                                  tr("key_single"), tr("key_cancel"), tr("remove"), tr("hex_only"),
                                  tr("save"), tr("key_ready"), tr("key_taken")};
          },
          [] { return rtl_language(); },
          [this](bool capturing) {
              if (!keys_) return;
              if (capturing) keys_->apply(false, {});
              keys_->capture(capturing);
              if (!capturing) apply_key_settings();
          },
          [this] {
              clear_faces();
              clear_previews();
              sound_watch_.reset();
          },
          [this](HWND window) {
              if (focus_ && !locked_ && !dimmed_) follow_focus(window);  // our own windows are not reported by Windows
          },
      }),
      welcome_({
          [this](bool start) {
              if (start != autostart_enabled()) set_autostart(start);
              settings_window_.refresh();
          },
          // Posted: the window is still closing when it asks.
          [this] { PostMessageW(window_, kOpenSettingsMessage, 0, 0); },
          [this] { store("general", "welcomed", "1"); },
      }) {
    record_events();
    migrate_wallpaper(settings_);
    migrate_looks(settings_);
    // Up to 1.0.1 a package knew the night light by the monitors only: whoever used it keeps that.
    if (is_packaged() && !settings_.get_int("night", "free", 0)) {
        settings_.set("night", "free", "1");
        if (settings_.get_int("general", "welcomed", 0) && settings_.get("night", "by").empty()) settings_.set("night", "by", "monitors");
    }
    // The way back is there until the computer starts anew.
    if (!settings_.get("wallpaper", "before").empty() && !session_mark(kWallpaperMark)) store("wallpaper", "before", "");
    load_language(settings_.get("general", "language"));
    update_icon();
    // At sign-in the taskbar may not exist yet; TaskbarCreated adds the icon then.
    tray_.add(window_, kTrayMessage, icon_);
    tip_.clear();
    // Read once at start, so the first open already shows the real values.
    refresh();
    // Also once: a monitor takes seconds to say what it offers, and a click should not wait for it.
    load_details();
    recall_update();
    recall_undo();
    start_events();
    arm_idle();
    watch_programs();
    arm_break();
    if (!settings_.get_int("general", "welcomed", 0)) show_welcome();
}

void Controller::show_welcome() {
    welcome_.open({tr("welcome_title"), tr("welcome_text"), tr("welcome_done"), tr("welcome_settings"),
                   // Offered ticked the first time; later it shows how it is.
                   tr("autostart"), autostart_enabled() || !settings_.get_int("general", "welcomed", 0),
                   {tr("welcome_step1"), tr("welcome_step2"), tr("welcome_step3"), tr("welcome_step4")}, rtl_language()});
}

void Controller::shut_down() {
    locked_ = false;
    battery_wanted_ = false;
    cancel_pending();
    end_idle();
    focus_after_present_ = false;
    stop_cleaning();
    set_presenting(false);
    if (focus_) set_focus_mode(false);  // the dimmed screens get their levels back
    restore_held();
    // Nobody is left to wake them later.
    if (!profile_off_.empty()) monitors_.set_profile_power(profile_off_, {});
    profile_off_.clear();
    give_colours_back();
}

Controller::~Controller() {
    shut_down();
    stop_events();
    watch_foreground(false, window_, kForegroundMessage);
    watch_exit(nullptr, window_, kForegroundMessage);
    forget_all_running();
    TrayWheel::stop();
    flyout_.close();
    tray_.remove();
    if (icon_) DestroyIcon(icon_);
    settings_window_.close();
    clear_faces();
    clear_previews();
    for (const HICON picture : tray_pictures_) {
        if (picture) DestroyIcon(picture);
    }
}
void Controller::show_icon(const TrayLook& look) {
    const HICON icon = make_tray_icon(instance_, look);
    if (!icon) return;
    tray_.set_icon(icon);
    if (icon_) DestroyIcon(icon_);
    icon_ = icon;
    look_ = look;
}

void Controller::update_icon() {
    TrayLook look = look_;
    look.style = parse_tray_style(settings_.get("tray", "style"));
    look.light_taskbar = light_taskbar();
    // A moon in dark mode, a sun in light mode; what is called a sun is always one.
    look.night = !light_theme() && look.style != TrayStyle::sun && look.style != TrayStyle::rays;
    look.scale = 100;
    look.angle = 0;

    const int level = state_.monitors.empty() ? -1 : linked_level();
    const bool follows = tray_moves(settings_);
    look.bright = !follows || bright_sun(level);
    target_step_ = follows && level >= 0 ? (level + 5) / 10 : kRestStep;

    BOOL motion = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &motion, 0);
    const bool changed = shown_level_ >= 0 && level >= 0 && level != shown_level_;
    const bool animate = motion && changed && follows;
    shown_level_ = level;

    const bool steps = look.style == TrayStyle::monilux || look.style == TrayStyle::rays;
    if (animate && steps) {
        if (target_step_ != look_.step) SetTimer(window_, kIconTimer, kIconFrameMs, nullptr);
    } else if (animate) {
        pulse_frame_ = 0;
        SetTimer(window_, kIconTimer, kIconFrameMs, nullptr);
    } else {
        look.step = target_step_;
    }
    if (!icon_ || !(look == look_)) show_icon(look);
    update_tip();
}

// One number when the monitors agree, otherwise one line each.
void Controller::update_tip() {
    std::wstring tip = L"Monilux";
    bool same = true;
    for (const auto& monitor : state_.monitors) same = same && monitor.percent == state_.monitors.front().percent;
    if (!state_.monitors.empty() && same) {
        tip += L" - " + percent_text(state_.monitors.front().percent);
    } else {
        for (const auto& monitor : state_.monitors) tip += L"\n" + monitor.label + L": " + percent_text(monitor.percent);
    }
    if (tip == tip_) return;
    tip_ = tip;
    tray_.set_tip(tip);
    if (wheel_tip_.shown()) show_wheel_tip();
}

void Controller::show_wheel_tip() {
    RECT icon{};
    if (flyout_.is_open() || !tray_.bounds(icon)) return;  // the panel shows the levels itself
    if (!wheel_tip_.shown()) tray_.show_tip(false);
    wheel_tip_.show(window_, tip_, icon, !taskbar_is_light(), rtl_language());
}

void Controller::hide_wheel_tip() {
    if (!wheel_tip_.shown()) return;
    wheel_tip_.hide();
    tray_.show_tip(!flyout_.is_open());
}

// Runs only while the icon is moving.
void Controller::animate_icon() {
    TrayLook look = look_;
    bool done;
    if (look.style == TrayStyle::monilux || look.style == TrayStyle::rays) {
        look.step = approach(look.step, target_step_);
        done = look.step == target_step_;
    } else if (look.style == TrayStyle::sun && !look.night) {
        look.angle = spin_angle(pulse_frame_++);
        done = pulse_frame_ >= kSpinFrames;
    } else {
        look.scale = pulse_scale(pulse_frame_++);
        done = pulse_frame_ >= kPulseFrames;
    }
    if (!(look == look_)) show_icon(look);
    if (done) KillTimer(window_, kIconTimer);
}

// Windows' own level follows what Monilux sets, so that the next key press goes on from there.
void Controller::move_panel(int percent) {
    if (!state_.panel) return;
    state_.panel = percent;
    panel_written_at_ = GetTickCount64();
    for (const auto& monitor : state_.monitors) {
        if (monitor.internal) return;  // written with the others
    }
    monitors_.set_brightness(L"", true, percent);
}

int Controller::linked_level() const {
    for (const auto& monitor : state_.monitors) {
        if (monitor.internal && state_.panel) return *state_.panel;
    }
    if (state_.monitors.empty()) return 0;
    int sum = 0;
    for (const auto& monitor : state_.monitors) sum += monitor.percent;
    return sum / static_cast<int>(state_.monitors.size());
}

int Controller::shown_monitors() const {
    return static_cast<int>(std::count_if(state_.monitors.begin(), state_.monitors.end(),
                                          [](const MonitorState& monitor) { return !monitor.hidden; }));
}

std::vector<FlyoutRow> Controller::rows() const {
    if (linked()) {
        FlyoutRow all{tr("all_monitors"), linked_level()};
        if (can_group()) all.pair = FlyoutRow::Pair::joined;  // parts them where they were joined
        return {all};
    }
    std::vector<FlyoutRow> result;
    const bool contrasts = has(Feature::panel_contrast), volumes = has(Feature::panel_volume);
    const bool inputs = has(Feature::panel_input), power = has(Feature::panel_power);
    // A group stands where its first monitor does; open, its monitors follow with sliders of their own.
    const auto members = group();
    std::vector<const MonitorState*> order;
    for (const auto& monitor : state_.monitors) {
        const bool member = !members.empty() && in_group(monitor);
        if (monitor.hidden || (member && &monitor != members.front())) continue;
        if (!member) order.push_back(&monitor);
        else order.insert(order.end(), members.begin(), members.end());
    }
    for (const MonitorState* shown : order) {
        const MonitorState& monitor = *shown;
        if (!members.empty() && in_group(monitor)) {
            if (shown == members.front()) result.push_back(group_row(members));
            if (std::find(expanded_.begin(), expanded_.end(), kGroupRow) == expanded_.end()) continue;
        }
        const MonitorDetails* details = nullptr;
        for (const auto& found : details_) {
            if (found.id == monitor.id && ((contrasts && found.contrast) || (volumes && found.volume) ||
                                           (inputs && !panel_inputs(found).empty()))) details = &found;
        }
        const bool dims = has(Feature::panel_dimming) && !monitor.software;
        const bool more = details || dims || (power && can_power(monitor));
        const bool open = more && std::find(expanded_.begin(), expanded_.end(), monitor.id) != expanded_.end();
        result.push_back({monitor.label, monitor.percent, monitor.id, FlyoutRow::Kind::brightness, more, open});
        result.back().pair = pair_state(monitor);
        result.back().range = range_text(limits_of(monitor));
        result.back().inside = !members.empty() && in_group(monitor);
        if (!open) continue;
        if (dims) result.push_back({tr("dimming_short"), shade_of(monitor), monitor.id, FlyoutRow::Kind::dimming});
        if (details && contrasts && details->contrast) result.push_back({tr("contrast"), *details->contrast, monitor.id, FlyoutRow::Kind::contrast});
        if (details && volumes && details->volume) result.push_back({tr("volume_short"), *details->volume, monitor.id, FlyoutRow::Kind::volume});
        // Its inputs, then the button that turns it off.
        FlyoutRow choices{monitor.label, 0, monitor.id, FlyoutRow::Kind::choices};
        if (details && inputs) {
            for (const std::uint8_t input : panel_inputs(*details)) choices.choices.push_back({L'\uE7F4', input_label(monitor.id, input), details->input == input});
        }
        if (power && can_power(monitor)) choices.choices.push_back({L'\uE7E8', tr("turn_off") + L" / " + tr("turn_on")});
        if (!choices.choices.empty()) result.push_back(std::move(choices));
    }
    return result;
}

// A shared card brings its monitors along; those that are not shown follow after the others.
void Controller::order_cards(const std::vector<std::wstring>& ids) {
    std::vector<std::wstring> order;
    const auto members = group();
    for (const std::wstring& id : ids) {
        if (id != kGroupRow) order.push_back(id);
        else for (const MonitorState* member : members) order.push_back(member->id);
    }
    for (const MonitorState& monitor : state_.monitors) {
        if (std::find(order.begin(), order.end(), monitor.id) == order.end()) order.push_back(monitor.id);
    }
    for (std::size_t i = 0; i < order.size(); ++i) settings_.set(monitor_section(order[i]), "order", std::to_string(i));
    save_settings(settings_);
    apply_monitor_settings();
    flyout_.update(rows(), linked());
    settings_window_.refresh();
}

void Controller::expand_row(const std::wstring& id) {
    // One open card at a time.
    const auto open = [this](std::wstring_view wanted) { return std::find(expanded_.begin(), expanded_.end(), wanted) != expanded_.end(); };
    const bool was_open = open(id);
    const auto members = group();
    // The card of a group stays open around its monitors.
    const bool inside = open(kGroupRow) && std::any_of(members.begin(), members.end(), [&](const auto* member) { return member->id == id; });
    expanded_.clear();
    if (inside) expanded_.push_back(kGroupRow);
    if (!was_open) expanded_.push_back(id);
    flyout_.update(rows(), linked());
}

void Controller::choose_in_card(const std::wstring& id, int choice) {
    for (MonitorDetails& details : details_) {
        if (details.id != id) continue;
        const auto inputs = has(Feature::panel_input) ? panel_inputs(details) : std::vector<std::uint8_t>{};
        if (choice < static_cast<int>(inputs.size())) {
            const int input = inputs[static_cast<std::size_t>(choice)];
            if (details.input == input) return;
            details.input = input;
            switch_input(id, input);
            flyout_.update(rows(), linked());
            settings_window_.refresh();
            return;
        }
    }
    toggle_power({id});
}

void Controller::load_details() {
    if (details_requested_) return;
    details_requested_ = true;
    read_details();
}

// Some monitors do not answer the first time, for example while they wake up.
bool Controller::details_missing() const {
    return std::any_of(state_.monitors.begin(), state_.monitors.end(), [this](const MonitorState& monitor) {
        return !monitor.internal && !monitor.software && std::none_of(details_.begin(), details_.end(),
                                                 [&](const MonitorDetails& found) { return found.id == monitor.id && !found.capabilities.empty(); });
    });
}

void Controller::refresh() {
    if (gate_.request()) monitors_.refresh();
}

LevelRange Controller::range_of(const MonitorState& monitor) const {
    const LevelRange limits = limits_of(monitor);
    if (monitor.internal || monitor.software || !has(Feature::match)) return limits;
    const std::string section = monitor_section(monitor.id);
    return with_match(limits, settings_.get_int(section, "match_at", 0), settings_.get_int(section, "match_level", 0));
}

LevelRange Controller::limits_of(const MonitorState& monitor) const {
    if (monitor.internal || monitor.software) return {};  // Windows owns the panel's range
    const std::string section = monitor_section(monitor.id);
    return make_range(settings_.get_int(section, "min", 0), settings_.get_int(section, "max", 100));
}

void Controller::write(const MonitorState& monitor) {
    // Some monitors wake up on any command: leave a switched off one alone.
    if (std::find(profile_off_.begin(), profile_off_.end(), monitor.id) != profile_off_.end()) return;
    sync_shades();
    if (monitor.software) return;
    if (monitor.internal) {
        state_.panel = monitor.percent;
        panel_written_at_ = GetTickCount64();
    }
    monitors_.set_brightness(monitor.id, monitor.internal, to_hardware(monitor.percent, range_of(monitor)));
}

void Controller::apply_monitor_settings() {
    for (auto& monitor : state_.monitors) {
        const std::string section = monitor_section(monitor.id);
        const std::wstring name = widen(settings_.get(section, "name"));
        monitor.label = name.empty() ? monitor.default_label : name;
        monitor.hidden = settings_.get_int(section, "hidden", 0) != 0;
        off_values_[monitor.id] = power_off_value(settings_.get(section, "powers"), settings_.get(section, "off") == "full");
    }
    monitors_.set_off_values(off_values_);
    // The user's order; without one, left to right as they stand.
    std::stable_sort(state_.monitors.begin(), state_.monitors.end(), [this](const MonitorState& a, const MonitorState& b) {
        return settings_.get_int(monitor_section(a.id), "order", 99) < settings_.get_int(monitor_section(b.id), "order", 99);
    });
}

void Controller::on_details(std::unique_ptr<std::vector<MonitorDetails>> details) {
    details_ = std::move(*details);
    details_ready_ = true;
    details_have_colours_ = std::any_of(details_.begin(), details_.end(), [](const MonitorDetails& found) { return found.colours_read; }) || details_.empty();
    colours_asked_ = false;
    if (++details_reads_ < kMostReads && details_missing()) details_requested_ = false;  // asked again when next needed
    const bool missed = std::any_of(details_.begin(), details_.end(), [](const MonitorDetails& found) { return found.colours_missed; });
    if (details_reads_ < kMostReads && (missed || (warm_by_monitors() && details_missing()))) load_colours();
    bool learned = false;  // kept: the lock key has no time to ask
    for (const MonitorDetails& found : details_) {
        const std::string section = monitor_section(found.id);
        if (found.power.empty() || settings_.get(section, "powers") == found.power) continue;
        settings_.set(section, "powers", found.power);
        learned = true;
    }
    if (learned) {
        save_settings(settings_);
        apply_monitor_settings();
    }
    sync_warmth();
    if (const int id = std::exchange(pending_profile_, 0)) apply_now(id, pending_hold_);
    settings_window_.refresh();
    flyout_.update(rows(), linked());
}

void Controller::level_from_user(const FlyoutRow& row, int percent) {
    if (row.kind == FlyoutRow::Kind::dimming) return set_shade(row.id, percent);
    if (row.kind != FlyoutRow::Kind::brightness) {
        const bool volume = row.kind == FlyoutRow::Kind::volume;
        for (MonitorDetails& details : details_) {
            if (details.id != row.id) continue;
            (volume ? details.volume : details.contrast) = percent;
            monitors_.set_feature(row.id, volume ? vcp::kVolume : vcp::kContrast, percent);
        }
        if (std::exchange(active_profile_, 0)) flyout_.update(rows(), linked());
        settings_window_.refresh();
        return;
    }
    std::vector<std::wstring> touched;
    for (const auto& monitor : state_.monitors) {
        if (linked() || monitor.id == row.id || (row.id == kGroupRow && in_group(monitor))) touched.push_back(monitor.id);
    }
    changed_by_hand(touched);
    cancel_ramp();
    gate_.changed();
    if (linked()) {
        set_all(percent);
    } else {
        for (auto& monitor : state_.monitors) {
            if (std::find(touched.begin(), touched.end(), monitor.id) == touched.end()) continue;
            monitor.percent = percent;
            write(monitor);
            update_icon();
        }
    }
    // The profile's chip goes out, undo comes up, a group and its monitors show each other's levels.
    flyout_.update(rows(), linked());
    settings_window_.refresh();
}

// Changes that follow each other closely are one: a drag, some notches of the wheel.
void Controller::remember_levels() {
    constexpr ULONGLONG kTogetherMs = 3000;
    constexpr UINT kUndoMs = 30'000;
    const ULONGLONG now = GetTickCount64();
    if (before_hand_.empty() || now - hand_at_ > kTogetherMs) {
        before_hand_.clear();
        for (const MonitorState& monitor : state_.monitors) before_hand_.emplace_back(monitor.id, on_scale({monitor.percent, shade_of(monitor)}));
    }
    hand_at_ = now;
    if (has(Feature::panel_undo)) SetTimer(window_, kUndoTimer, kUndoMs, nullptr);
}

void Controller::forget_levels() {
    KillTimer(window_, kUndoTimer);
    const bool offered = can_undo();
    before_hand_.clear();
    hand_at_ = 0;
    if (offered) flyout_.update(rows(), linked());
}

bool Controller::can_undo() const {
    return has(Feature::panel_undo) && std::any_of(before_hand_.begin(), before_hand_.end(), [this](const auto& kept) {
        const auto monitor = std::find_if(state_.monitors.begin(), state_.monitors.end(), [&](const auto& found) { return found.id == kept.first; });
        return monitor != state_.monitors.end() && on_scale({monitor->percent, shade_of(*monitor)}) != kept.second;
    });
}

void Controller::undo_levels() {
    if (locked_ || !can_undo()) return;
    const auto kept = std::exchange(before_hand_, {});
    hand_at_ = 0;
    std::vector<std::wstring> ids;
    for (const auto& level : kept) ids.push_back(level.first);
    changed_by_hand(ids);  // remembers what is given up
    hand_at_ = 0;          // the next change is one of its own
    cancel_ramp();
    gate_.changed();
    for (const auto& [id, level] : kept) {
        for (MonitorState& monitor : state_.monitors) {
            if (monitor.id == id) set_level(monitor, level);
        }
    }
    move_panel(linked_level());
    update_icon();
    flyout_.update(rows(), linked());
    settings_window_.refresh();
}

void Controller::set_all(int percent) {
    gate_.changed();
    for (auto& monitor : state_.monitors) {
        monitor.percent = percent;
        write(monitor);
    }
    move_panel(percent);
    update_icon();
}

// From the start, as if they had just been connected: one that did not answer gets another chance.
void Controller::find_monitors() {
    monitors_.displays_changed();
    layers_.displays_changed();
    watch_attached();
    details_.clear();
    details_requested_ = false;
    details_ready_ = false;
    warmed_.clear();
    colours_asked_ = false;
    details_reads_ = 0;
    cancel_ramp();
    gate_.changed();
    synced_at_ = 0;
    refresh();
}

void Controller::open_flyout() {
    // The click that just closed it must not open it again.
    if (GetTickCount64() - flyout_closed_at_ < 300) return;
    hide_wheel_tip();
    tray_.show_tip(false);  // it would lie over the buttons of the panel and take their clicks
    flyout_.show(rows(), linked(), flyout_anchor());  // the last known values at once
    load_details();
    refresh();                              // then the real ones
}

void Controller::on_snapshot(std::unique_ptr<Snapshot> snapshot) {
    if (!gate_.accept()) {
        refresh();  // something changed while this one was being read
        return;
    }
    const std::vector<MonitorState> known = std::exchange(state_, std::move(*snapshot)).monitors;
    take_software_monitors();
    log_event("monitors read: " + std::to_string(state_.monitors.size()));
    // Settings of earlier versions, once; the monitors name their sections.
    if (settings_.get("schedule", "entries").empty()) {
        std::vector<std::string> ids;
        for (const auto& monitor : state_.monitors) ids.push_back(narrow(monitor.id));
        migrate_schedule(settings_, ids);
        save_settings(settings_);
    }
    for (auto& monitor : state_.monitors) {
        const LevelRange range = range_of(monitor);
        const auto before = std::find_if(known.begin(), known.end(), [&](const auto& found) { return found.id == monitor.id; });
        // Several percents may share a level: the one that was asked for stays.
        const bool same = before != known.end() && to_hardware(before->percent, range) == monitor.percent;
        monitor.percent = same ? before->percent : from_hardware(monitor.percent, range);
    }
    apply_monitor_settings();
    sync_shades();
    // The program may have ended, or the computer restarted, while the lock had them off.
    if (!locked_ && !std::exchange(woke_at_start_, true)) {
        auto asleep = power_targets();
        if (!settings_.get("keys", "toggle").empty()) {
            for (const std::wstring& id : key_targets()) {
                if (std::find(asleep.begin(), asleep.end(), id) == asleep.end()) asleep.push_back(id);
            }
        }
        monitors_.wake_sleeping(asleep);
    }
    if (!dimmed_ && !before_idle_.empty()) restore_idle();  // one that was still waking up then
    // While dimmed the values read back are the dimmed ones: that is what they are.
    synced_at_ = GetTickCount64();
    // One that did not answer while the others were made warmer.
    if (warm_by_monitors() && night_on().value_or(false) && details_ready_ && details_reads_ < kMostReads && details_missing()) load_colours();
    update_icon();
    flyout_.update(rows(), linked());
    watch_panel();
    run_schedule();
    settings_window_.refresh();
    if (wheel_delta_ || key_change_) apply_wheel();
}

void Controller::on_wheel(int delta) {
    wheel_delta_ += delta;
    move_levels();
}

void Controller::move_by_key(int direction) {
    key_change_ += direction * step_of("key_step");
    move_levels();
}

int Controller::step_of(const char* key) const { return std::clamp(settings_.get_int("keys", key, 5), 1, 25); }

int Controller::waiting_change() const { return wheel_delta_ / WHEEL_DELTA * step_of("step") + key_change_; }

void Controller::move_levels() {
    if (!gate_.pending() && synced_at_ && GetTickCount64() - synced_at_ < kFreshMs) {
        apply_wheel();
    } else {
        preview_wheel();  // the icon and its tooltip answer at once
        refresh();        // written when the values arrive
    }
}

// Shows where the wheel is heading, without touching what is known about the monitors.
void Controller::preview_wheel() {
    const int change = waiting_change();
    if (!change || locked_ || state_.monitors.empty()) return;
    const Snapshot known = state_;
    for (auto& monitor : state_.monitors) {
        monitor.percent = step_level({monitor.percent, shade_of(monitor)}, change, has(Feature::dimming)).percent;
    }
    if (state_.panel) state_.panel = std::clamp(*state_.panel + change, 0, 100);
    update_icon();
    state_ = known;
}

void Controller::apply_wheel() {
    const int change = waiting_change();
    wheel_delta_ %= WHEEL_DELTA;  // what is not a whole notch yet
    key_change_ = 0;
    if (!change || state_.monitors.empty()) return;
    step_levels(change);
}

void Controller::show_menu(POINT at) {
    hide_wheel_tip();
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, kCommandOpen, tr("open").c_str());
    AppendMenuW(menu, MF_STRING, kCommandSettings, tr("settings").c_str());
    if (has(Feature::menu_night) && night_follows()) {
        const UINT checked = night_skipped() ? MF_CHECKED : MF_UNCHECKED;
        AppendMenuW(menu, MF_STRING | checked, kCommandSkipNight, tr("not_tonight").c_str());
    }
    if (has(Feature::menu_pause) && schedule_on()) {
        const std::wstring label = tr("pause_schedule") + (paused_until_ ? L"  (" + clock_of(paused_until_) + L")" : L"");
        if (HMENU hold = hold_menu(kCommandHold)) AppendMenuW(menu, MF_POPUP | (paused_ ? MF_CHECKED : 0u), reinterpret_cast<UINT_PTR>(hold), label.c_str());
    }
    if (has(Feature::menu_focus) && focus_possible()) AppendMenuW(menu, MF_STRING | (focus_ ? MF_CHECKED : 0u), kCommandFocus, tr("focus_mode").c_str());
    if (has(Feature::menu_present)) AppendMenuW(menu, MF_STRING | (presenting_ ? MF_CHECKED : 0u), kCommandPresent, tr("present").c_str());
    if (has(Feature::menu_cleaning)) AppendMenuW(menu, MF_STRING, kCommandClean, tr("cleaning").c_str());
    if (has(Feature::menu_awake)) awake_menu(menu, kCommandAwake);
    if (has(Feature::menu_refresh)) AppendMenuW(menu, MF_STRING, kCommandRefresh, tr("read_again").c_str());
    // Saved profiles are one click away.
    bool separated = false;
    for (const int id : has(Feature::menu_profiles) ? saved_profiles() : std::vector<int>{}) {
        if (!separated) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        separated = true;
        std::wstring name = profile_name(id);
        // A single & would underline the next letter.
        for (std::size_t amp = 0; (amp = name.find(L'&', amp)) != std::wstring::npos; amp += 2) name.insert(amp, 1, L'&');
        AppendMenuW(menu, MF_STRING | (id == active_profile_ ? MF_CHECKED : 0u), kCommandProfile + id, name.c_str());
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCommandExit, tr("exit").c_str());
    SetMenuDefaultItem(menu, kCommandOpen, FALSE);
    set_dark_menus(!light_theme());
    // Without this the menu would not close on an outside click.
    SetForegroundWindow(window_);
    TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | (rtl_language() ? TPM_LAYOUTRTL : 0u), at.x, at.y, window_, nullptr);
    PostMessageW(window_, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

void Controller::on_tray(WPARAM wparam, LPARAM lparam) {
    switch (LOWORD(lparam)) {
    case NIN_SELECT:
    case NIN_KEYSELECT:
        open_flyout();
        break;
    case NIN_BALLOONUSERCLICK:
        open_notice();
        break;
    case WM_CONTEXTMENU:
        show_menu({GET_X_LPARAM(wparam), GET_Y_LPARAM(wparam)});
        break;
    case WM_MOUSEMOVE: {
        RECT icon{};
        POINT pointer{};
        if (settings_.get_int("wheel", "enabled", 1) && tray_.bounds(icon) && GetCursorPos(&pointer) && PtInRect(&icon, pointer)) {
            TrayWheel::watch(window_, kWheelMessage, icon);
        }
        break;
    }
    }
}

bool Controller::handle(UINT message, WPARAM wparam, LPARAM lparam) {
    if (handle_event(message, wparam, lparam)) return true;
    static const UINT taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    if (message == taskbar_created) {
        tray_.add(window_, kTrayMessage, icon_);
        tip_.clear();
        update_tip();
        return true;
    }
    switch (message) {
    case WM_ENDSESSION:
        // Windows may end the process right after this: finish the writes now.
        if (wparam) {
            shut_down();
            monitors_.flush();
        }
        return false;
    case kTrayMessage:
        on_tray(wparam, lparam);
        return true;
    case kSnapshotMessage:
        on_snapshot(std::unique_ptr<Snapshot>(reinterpret_cast<Snapshot*>(lparam)));
        return true;
    case kColoursMessage:
        on_colours(*std::unique_ptr<std::wstring>(reinterpret_cast<std::wstring*>(lparam)), static_cast<MonitorService::Colours>(wparam));
        return true;
    case kDetailsMessage:
        on_details(std::unique_ptr<std::vector<MonitorDetails>>(reinterpret_cast<std::vector<MonitorDetails>*>(lparam)));
        return true;
    case kSoundMessage:
        if (!sound_watch_) return true;
        if (wparam) {  // other outputs than those it knows
            sound_watch_.reset();
            sound_watch_ = std::make_unique<SoundWatch>(window_, kSoundMessage);
        }
        monitors_.read_sounds(kSoundsMessage);
        return true;
    case kSoundsMessage: {
        const auto sounds = std::unique_ptr<std::map<std::wstring, SoundOutput>>(reinterpret_cast<std::map<std::wstring, SoundOutput>*>(lparam));
        for (MonitorDetails& found : details_) {
            const auto sound = sounds->find(found.id);
            const SoundOutput output = sound == sounds->end() ? SoundOutput{} : sound->second;
            found.sound = output.id;
            found.sound_here = output.current;
            found.sound_volume = output.volume;
        }
        settings_window_.refresh();
        return true;
    }
    case kInputMessage: {
        const auto id = std::unique_ptr<std::wstring>(reinterpret_cast<std::wstring*>(lparam));
        for (MonitorDetails& found : details_) {
            if (found.id != *id || !wparam || found.input == static_cast<int>(wparam)) continue;
            found.input = static_cast<int>(wparam);
            flyout_.update(rows(), linked());
            settings_window_.refresh();
        }
        return true;
    }
    case kCodeMessage:
        on_code_sent(wparam != 0, static_cast<int>(lparam));
        return true;
    case kTransferMessage:
        if (wparam == 2) save_diagnostics();
        else transfer(wparam != 0);
        return true;
    case WM_COPYDATA:
        return on_command(reinterpret_cast<HWND>(wparam), *reinterpret_cast<const COPYDATASTRUCT*>(lparam));
    case kLooksMessage:
        apply_looks();
        remember_accent();
        return true;
    case kPictureMessage:
        choose_wallpaper();
        return true;
    case kProgramMessage:
        choose_program(static_cast<int>(wparam));
        return true;
    case kFactoryMessage:
        on_factory_reset(std::unique_ptr<FactoryResult>(reinterpret_cast<FactoryResult*>(lparam)));
        return true;
    case kTrialMessage:
        on_off_trial(static_cast<OffTrial>(wparam));
        return true;
    case kRunningMessage:
        forget_running(static_cast<DWORD>(wparam));
        update_awake();
        return true;
    case kForegroundMessage:
        on_foreground(reinterpret_cast<HWND>(wparam));
        return true;
    case kCleanedMessage:
        settings_window_.refresh();
        return true;
    case kOpenSettingsMessage:
        wparam ? show_updated() : open_settings();
        return true;
    case kWheelMessage:
        if (lparam) {  // the pointer has left the icon
            hide_wheel_tip();
            return true;
        }
        on_wheel(static_cast<short>(wparam) * (settings_.get_int("wheel", "invert", 0) ? -1 : 1));
        show_wheel_tip();
        return true;
    case WM_COMMAND:
        if (LOWORD(wparam) == kCommandOpen) open_flyout();
        if (LOWORD(wparam) == kCommandExit) DestroyWindow(window_);
        if (LOWORD(wparam) == kCommandSettings) open_settings();
        if (LOWORD(wparam) == kCommandSkipNight) skip_tonight();
        if (LOWORD(wparam) == kCommandPresent) set_presenting(!presenting_);
        if (LOWORD(wparam) == kCommandClean) clean_screens();
        if (LOWORD(wparam) == kCommandRefresh) {
            find_monitors();
            open_flyout();  // shows what was found
        }
        if (LOWORD(wparam) == kCommandFocus) set_focus_mode(!focus_);
        if (LOWORD(wparam) >= kCommandHold && LOWORD(wparam) < kCommandProfile) hold_schedule(LOWORD(wparam) - kCommandHold);
        if (LOWORD(wparam) >= kCommandAwake && LOWORD(wparam) < kCommandHold) on_awake_menu(LOWORD(wparam) - kCommandAwake);
        if (LOWORD(wparam) > kCommandProfile) choose_profile(LOWORD(wparam) - kCommandProfile);
        return true;
    case WM_TIMER:
        if (wparam != kIconTimer) return false;  // the others: controller_events.cpp
        animate_icon();
        return true;
    case WM_DISPLAYCHANGE:
        log_event("displays changed");
        find_monitors();
        return false;
    case WM_SETTINGCHANGE:
        if (lparam && lstrcmpW(reinterpret_cast<const wchar_t*>(lparam), L"ImmersiveColorSet") == 0) {
            update_icon();
            flyout_.theme_changed();
            PostMessageW(window_, kLooksMessage, 0, 0);
        }
        // The way Windows writes the time may have changed.
        if (lparam && lstrcmpW(reinterpret_cast<const wchar_t*>(lparam), L"intl") == 0) settings_window_.refresh();
        return false;
    default:
        return false;
    }
}

}  // namespace monilux
