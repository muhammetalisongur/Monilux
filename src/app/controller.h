#pragma once

#include <windows.h>

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <thread>

#include "app/keys.h"
#include "app/monitor_service.h"
#include "app/tray.h"
#include "app/tray_icons.h"
#include "platform/sound_share.h"
#include "platform/sound_watch.h"
#include "core/awake.h"
#include "core/clock_schedule.h"
#include "core/command.h"
#include "core/features.h"
#include "core/monitor_prefs.h"
#include "core/profiles.h"
#include "core/refresh_gate.h"
#include "core/schedule_list.h"
#include "core/settings.h"
#include "core/shade.h"
#include "core/shortcuts.h"
#include "core/sun.h"
#include "core/wallpaper_state.h"
#include "platform/geocode.h"
#include "platform/location.h"
#include "platform/looks.h"
#include "ui/settings_window.h"
#include "ui/flyout.h"
#include "ui/shades.h"
#include "ui/tray_tip.h"
#include "ui/welcome_window.h"

namespace monilux {

inline constexpr UINT kOpenSettingsMessage = WM_APP + 4;  // WPARAM: 1 on the About page
inline constexpr UINT kSearchMessage = WM_APP + 13;
inline constexpr UINT kColoursMessage = WM_APP + 27;  // WPARAM: MonitorService::Colours, LPARAM: std::wstring*, the monitor
inline constexpr UINT kDetailsMessage = WM_APP + 14;
inline constexpr UINT kUpdateMessage = WM_APP + 16;
inline constexpr UINT kInstallMessage = WM_APP + 28;  // WPARAM: percent downloaded, 101 being installed, 102 it failed
inline constexpr UINT_PTR kRampTimer = 5, kIdleTimer = 6, kScreenOffTimer = 7, kProfileTimer = 8, kBreakTimer = 9, kLightTimer = 10,
                          kAwakeTimer = 11, kFullScreenTimer = 12, kAttachedTimer = 13, kWarmthTimer = 14, kUpdatedTimer = 15, kUndoTimer = 16, kInputTimer = 17;
inline constexpr int kMostReads = 4;  // of what a monitor can do: then it has nothing to say
inline constexpr int kAwakeMinutes[] = {30, 60, 120, 240};  // offered in the menu
inline constexpr UINT kRampStepMs = 150;
inline constexpr UINT kForegroundMessage = WM_APP + 17;
inline constexpr UINT kRunningMessage = WM_APP + 23;  // WPARAM: a program that kept the screen on has ended
inline constexpr wchar_t kWallpaperMark[] = L"wallpaper.before";  // session mark: the wallpaper from before is known
inline constexpr UINT kPictureMessage = WM_APP + 25;  // choose the wallpaper of picture_for_
inline constexpr UINT kProgramMessage = WM_APP + 29;  // WPARAM: the profile a program is chosen for, 0 for keeping the screen on
inline constexpr UINT kInputMessage = WM_APP + 30;  // WPARAM: the input a monitor shows, LPARAM: std::wstring*, the monitor
inline constexpr UINT kSoundMessage = WM_APP + 31;   // the sound outputs or their volume changed
inline constexpr UINT kSoundsMessage = WM_APP + 32;  // LPARAM: std::map<std::wstring, SoundOutput>*, by monitor
inline constexpr UINT kStoreMessage = WM_APP + 34;   // WPARAM: what the Store says of a newer package, see ask_store_update()
inline constexpr UINT kLooksMessage = WM_APP + 33;   // the theme was changed: what goes with it follows
inline constexpr UINT kCleanedMessage = WM_APP + 24;  // the black screens are gone
inline constexpr UINT kCodeMessage = WM_APP + 18;   // a VCP code was tried
inline constexpr UINT kTrialMessage = WM_APP + 19;  // full off was tried
inline constexpr UINT kTransferMessage = WM_APP + 21;  // WPARAM: 0 save the settings to a file, 1 read them, 2 save diagnostics
inline constexpr UINT kLightMessage = WM_APP + 22;  // WPARAM: tenths of a lux
inline constexpr UINT kFactoryMessage = WM_APP + 20;  // a monitor was given its factory values
inline constexpr wchar_t kGroupRow[] = L"group";  // stands for a monitor id in the panel
std::string monitor_section(const std::wstring& id);  // its section in the settings file

// Which half of the day it is, and the seconds until that may change.
struct DayNight {
    bool night = false;
    std::int64_t wait = 0;
    bool turns = false;  // the other one begins after that, not only another part of the same
};

// Owns the tray icon, the flyout and the last known monitor state. UI thread only.
std::wstring range_text(const LevelRange& range);  // for people, empty when it is the whole one

class Controller {
public:
    Controller(HINSTANCE instance, HWND window);
    ~Controller();

    // false when the message is not one of the controller's.
    bool handle(UINT message, WPARAM wparam, LPARAM lparam);

private:
    std::vector<FlyoutRow> rows() const;
    int shown_monitors() const;  // how many of them the panel shows
    // One slider for all of them: it needs more than one monitor in the panel.
    bool linked() const { return linked_ && shown_monitors() > 1; }
    // Keeping one screen bright needs another screen to darken; while it is on it stays
    // offered everywhere, so that it can be turned off again.
    bool focus_possible() const { return focus_ || state_.monitors.size() > 1; }
    int linked_level() const;
    void level_from_user(const FlyoutRow& row, int percent);
    void expand_row(const std::wstring& id);
    void remember_levels();  // before a change by hand
    bool can_undo() const;
    void forget_levels();    // undo is offered for a while only
    void undo_levels();      // once more brings them back again
    void order_cards(const std::vector<std::wstring>& ids);
    void choose_in_card(const std::wstring& id, int choice);
    void load_details();  // contrast, volume and inputs, once
    bool details_missing() const;
    void set_all(int percent);
    void move_panel(int percent);
    std::vector<int> saved_profiles() const;
    LevelRange range_of(const MonitorState& monitor) const;
    LevelRange limits_of(const MonitorState& monitor) const;  // without the match
    // controller_group.cpp
    bool in_group(const MonitorState& monitor) const;
    std::vector<const MonitorState*> group() const;
    bool can_group() const;
    FlyoutRow::Pair pair_state(const MonitorState& monitor) const;
    void pair_monitor(const std::wstring& id);  // its button in the panel
    void link_when_all();
    FlyoutRow group_row(const std::vector<const MonitorState*>& members) const;
    void slider_rows(std::vector<Item>& items);
    // controller_attached.cpp
    std::vector<std::string> attached_monitors() const;
    void watch_attached();
    void on_attached_timer();
    void attached_row(std::vector<Item>& items, int id);
    // controller_present.cpp
    int present_level() const;
    void set_presenting(bool on);
    void apply_present_level();
    void present_rows(std::vector<Item>& items);
    void clean_screens();
    void cleaning_rows(std::vector<Item>& items);
    void order_rows(std::vector<Item>& items);
    // controller_match.cpp
    bool can_match() const;
    bool matched() const;
    void match_monitors();
    void unmatch_monitors();
    void match_rows(std::vector<Item>& items);
    void write(const MonitorState& monitor);  // its level to the hardware, through its range
    // Darkening below 0 %, controller_dimming.cpp.
    int shade_of(const MonitorState& monitor) const;
    void set_shade(const std::wstring& id, int shade);  // by hand; its brightness goes to 0 %
    void set_level(MonitorState& monitor, int at);  // on the scale that goes on below 0 %, and written
    std::wstring level_text(int percent, int shade) const;
    void step_monitor(MonitorState& monitor, int change);  // on below 0 %, and written
    void sync_shades();  // the layers follow the levels
    void take_software_monitors();  // of a fresh reading: those that stay, with their levels
    void dimming_row(std::vector<Item>& items, const MonitorState& monitor);
    void apply_monitor_settings();            // own names and visibility
    void on_details(std::unique_ptr<std::vector<MonitorDetails>> details);
    void open_flyout();
    void show_welcome();
    void refresh();
    void find_monitors();
    void on_snapshot(std::unique_ptr<Snapshot> snapshot);
    void on_wheel(int delta);
    void move_by_key(int direction);
    void move_levels();
    int step_of(const char* key) const;  // "step" of the wheel, "key_step" of the keys: percent
    int waiting_change() const;
    void apply_wheel();
    void preview_wheel();
    void on_tray(WPARAM wparam, LPARAM lparam);
    void update_icon();
    void update_tip();
    void show_wheel_tip();
    void hide_wheel_tip();
    void show_icon(const TrayLook& look);
    void animate_icon();
    void show_menu(POINT at);

    // settings_pages.cpp
    void open_settings();
    std::vector<SettingsPage> pages() const;
    std::vector<Item> page_items(int page);
    void general_page(std::vector<Item>& items);
    void monitors_page(std::vector<Item>& items);
    void monitor_rows(std::vector<Item>& items, std::size_t index);
    void detail_rows(std::vector<Item>& items, const MonitorState& monitor);
    void schedule_rows(std::vector<Item>& items);
    void level_rows(std::vector<Item>& items, const ScheduleEntry& entry);
    // controller_keys.cpp
    void keys_page(std::vector<Item>& items);
    void assigned_key_rows(std::vector<Item>& items);
    void key_option_rows(std::vector<Item>& items);
    bool step_available(ShortcutStep::Action action) const;
    void shortcut_rows(std::vector<Item>& items);
    Item key_row(const std::wstring& id, std::wstring label, const std::string& section, const std::string& key);
    std::wstring shortcut_name(const Shortcut& shortcut) const;
    std::wstring owner_name(const KeyOwner& owner) const;
    void on_key(int job);
    void run_shortcut(const Shortcut& shortcut);
    bool run_step(const ShortcutStep& step);  // true when levels changed
    void step_rows(std::vector<Item>& items, const Shortcut& shortcut, std::size_t index);
    std::wstring step_name(const ShortcutStep& step) const;
    std::wstring monitor_name(const std::string& id) const;
    bool can_power(const MonitorState& monitor) const;  // as far as the monitor said
    void edit_shortcut(int id, const std::function<void(Shortcut&)>& edit);
    void on_code_sent(bool accepted, int value);
    // settings_pages.cpp
    void off_rows(std::vector<Item>& items, const MonitorState& monitor);
    void on_off_trial(OffTrial result);
    void toggle_screens();
    void toggle_power(const std::vector<std::wstring>& ids);
    void screens_off();
    void peek_flyout();
    POINT flyout_anchor() const;
    // controller_about.cpp
    void about_page(std::vector<Item>& items);
    void support_page(std::vector<Item>& items);
    Item banner(const wchar_t* id, std::wstring title, std::wstring line);  // the logo beside them
    void open_off_method(const std::wstring& monitor);
    void update_rows(std::vector<Item>& items);
    void open_notice();
    void open_about();
    void check_updates(bool by_hand);
    void recall_update();
    void install_update();
    void on_install(int state);
    void show_updated();
    void daily_update_check();
    void on_update(std::unique_ptr<std::string> found);
    void finish_update(const std::string& found);
    void ask_reset();
    void reset_settings();
    void replace_settings(const Settings& next);  // the old file is kept as a backup
    void replaced(const wchar_t* row, const char* status);
    void undo_row(std::vector<Item>& items, const wchar_t* row);
    void ask_undo();
    void undo_replacing();
    Question replacing_question(const Settings& next) const;  // with what would change
    void offer_undo(const std::wstring& row);
    void recall_undo();
    // controller_transfer.cpp
    void transfer_rows(std::vector<Item>& items);
    void transfer(bool import);
    void ask_import(Settings next);
    // controller_diagnostics.cpp
    void project_rows(std::vector<Item>& items);
    void diagnostic_rows(std::vector<Item>& items);
    void record_events();  // or not, as the settings say
    void save_diagnostics();
    std::wstring transfer_text() const;
    std::string diagnostics() const;
    // controller_commands.cpp
    bool on_command(HWND from, const COPYDATASTRUCT& data);
    CommandResult run_command(const std::vector<std::string>& arguments, std::string& answer);

    // controller_features.cpp
    bool has(Feature feature) const { return feature_on(settings_, feature); }
    void features_page(std::vector<Item>& items);
    void features_changed();  // stops or starts what depends on them
    // controller_ambient.cpp
    bool feature_possible(Feature feature) const;  // this computer has what it needs
    bool light_on() const;
    void watch_room_light();
    void on_light(double lux);
    void apply_light();
    void light_rows(std::vector<Item>& items);
    void on_power();
    void use_battery_profile();
    // The one profile for running on battery, and the one for games.
    Item only_profile(const wchar_t* row, const char* section, const char* label, const char* detail, int id, std::function<void(int)> chosen);
    void battery_row(std::vector<Item>& items, int id);
    std::optional<int> game_profile() const;  // the one that comes up with any game
    void game_row(std::vector<Item>& items, int id);
    // controller_warmth.cpp
    bool warm_by_monitors() const;  // the night light: by their colours, not by Windows
    int warmth() const;
    std::optional<bool> night_on() const;
    bool switch_night(bool on);
    void end_preview();
    void sync_warmth();
    void load_colours();
    void read_details();
    void on_colours(const std::wstring& id, MonitorService::Colours outcome);
    void give_colours_back();
    void choose_night_source(bool monitors);
    void warmth_rows(std::vector<Item>& items, bool joined, bool on);
    void set_day_time(const std::string& section, const std::string& key, int minute);
    // controller_awake.cpp
    void update_awake();
    void watch_awake_programs();
    // controller_programs.cpp
    // Programs in the lists of the settings; kept until the window closes.
    struct ProgramFace {
        std::wstring file, name;
        HICON icon = nullptr;
    };
    const ProgramFace& program_face(const std::string& file, const std::wstring& path = {});
    const ProgramFace& chosen_face(const std::string& file);  // of one in the settings
    void clear_faces();
    Item chosen_program(std::wstring id, const std::string& file, std::function<void()> remove);
    Item program_choice(std::wstring id, const char* label, int profile, const std::vector<std::string>& chosen);  // profile 0: keeping the screen on
    bool program_taken(int profile, const std::string& file) const;
    void take_program(int profile, const std::string& file, const std::wstring& name, const std::wstring& path);
    void choose_program(int profile);
    void awake_program_rows(std::vector<Item>& items);
    bool awake_by_programs() const;
    void choose_awake(AwakeMode mode, int minutes = 0);
    void watch_full_screen();
    void on_display_power(LPARAM lparam);
    void arm_full_screen();
    void on_full_screen_timer();
    void awake_menu(HMENU menu, UINT first_command);
    void on_awake_menu(UINT choice);
    void awake_rows(std::vector<Item>& items);
    // controller_factory.cpp
    void factory_rows(std::vector<Item>& items, const MonitorState& monitor);
    void ask_factory_reset(const std::wstring& id);
    void factory_reset(const std::wstring& id);
    void undo_factory_reset();
    void on_factory_reset(std::unique_ptr<FactoryResult> result);

    // controller_idle.cpp
    std::uint64_t idle_limit() const;
    void arm_idle();
    void on_idle_timer();
    void end_idle();
    void blank_screens();  // dark until somebody is there again; the computer stays awake
    void turn_screens_off();
    void restore_idle();  // the levels from before, where the monitor is there
    void idle_rows(std::vector<Item>& items);
    Item toggle(const wchar_t* id, const char* label, const char* section, const char* key, bool fallback,
                std::function<void()> after = {});
    void store(const std::string& section, const std::string& key, const std::string& value);
    void search(const std::wstring& query);
    void day_page(std::vector<Item>& items);
    void night_rows(std::vector<Item>& items);
    void theme_rows(std::vector<Item>& items);
    void wallpaper_rows(std::vector<Item>& items);
    void theme_conditions(std::vector<Item>& items);
    void slide_rows(std::vector<Item>& items, bool light);
    // The tabs for the light and the dark theme of a card; the one in force is open at first.
    bool theme_tab(std::vector<Item>& items, const std::string& card, std::function<void(bool)> chosen = {});
    // One theme's wallpaper, of one monitor or, with an empty one, of all: its row and the gallery under it.
    void gallery(std::vector<Item>& items, bool light, const std::wstring& monitor);
    void pick_wallpaper(bool light, const std::wstring& monitor, const std::wstring& choice);
    // How the picture of a monitor lies on it; empty for the one way of all.
    int wallpaper_layout(bool light, const std::wstring& monitor) const;
    bool layouts_differ(bool light) const;  // which Windows itself cannot do
    Item layout_row(const std::wstring& id, int shown, bool span, std::function<void(int)> chosen);
    std::wstring wallpaper_choice(bool light, const std::wstring& monitor = {}) const;
    bool wallpaper_each() const;  // a picture of its own for each monitor
    void wallpaper_again();
    void apply_wallpaper();
    void show_wallpaper(bool light);
    void keep_wallpaper();
    bool own_wallpaper(const Wallpaper& shown) const;
    HICON preview_of(const std::wstring& choice);  // a picture, a folder, a colour or a blend
    // controller_looks.cpp: the accent colour and the pointers, which go with the theme too
    void apply_looks();      // the wallpaper as well
    void give_back_looks();  // as Windows had them before
    void looks_rows(std::vector<Item>& items);
    void apply_accent(bool wanted);
    void release_wallpaper();  // turned off as a feature: the one from before comes back
    void release_night();
    void remember_accent();  // the one Windows took from the wallpaper
    void own_accent_rows(std::vector<Item>& items, bool light, unsigned colour, std::function<void(const std::string&)> pick);
    void accent_rows(std::vector<Item>& items);
    void pointer_rows(std::vector<Item>& items);
    void apply_pointers(bool wanted);
    HICON pointer_view(const std::wstring& file, int size);
    HICON accent_view(unsigned colour, bool light, bool moving = false);
    AccentPlaces accent_shown(bool light) const;
    void clear_previews();
    void choose_wallpaper();
    void day_time_rows(std::vector<Item>& items, const std::string& section);
    void appearance_again();
    // controller_profiles.cpp
    std::wstring input_label(const std::wstring& monitor, std::uint8_t input) const;  // its own name first
    std::wstring default_input_label(const std::wstring& monitor, std::uint8_t input) const;
    void switch_input(const std::wstring& monitor, int input);
    void check_inputs();
    void sync_sound_share();
    bool can_share_sound() const;  // two monitors have speakers
    void sound_rows(std::vector<Item>& items);
    std::vector<std::uint8_t> panel_inputs(const MonitorDetails& details) const;
    std::wstring profile_name(int id) const;
    bool profile_saved(int id) const;
    void capture_profile(int id);
    // `hold`: what is there now comes back later (after a time, or when the program leaves).
    void apply_profile(int id);
    void apply_profile(int id, bool hold);
    void apply_now(int id, bool hold);
    void choose_profile(int id);  // chip, menu or key: again on the one in use goes back
    bool can_go_back(int id) const;
    void cancel_pending();
    void wake_profile_screens();
    void delete_profile(int id);
    void restore_held();
    void shut_down();  // what Monilux changed for now is given back
    // What a monitor shows apart from idle dimming and focus mode.
    int resting_level(const MonitorState& monitor) const;
    void changed_by_hand(const std::vector<std::wstring>& ids);
    void forget_held();
    void watch_programs();
    // controller_focus.cpp
    void set_focus_mode(bool on);
    void focus_on(const std::wstring& id);
    void follow_focus(HWND window);
    void apply_focus_level();
    void arm_break();
    void on_break_timer();
    void break_sound_rows(std::vector<Item>& items);
    void comfort_rows(std::vector<Item>& items);
    // A section header: closed it shows summary, a click opens what belongs under it. With an
    // icon it is a card of the page, and of those only one is open at a time.
    bool section(std::vector<Item>& items, const std::wstring& id, std::wstring label, std::wstring summary, wchar_t icon = 0);
    // The rows from here on belong to the card above them.
    static void join(std::vector<Item>& items, std::size_t from);
    void on_foreground(HWND window);
    ProfileMonitor current_values(const MonitorState& monitor) const;
    void set_values(MonitorState& monitor, const ProfileMonitor& values);
    void profile_monitor_rows(std::vector<Item>& items, int id, const MonitorState& monitor);
    void profile_time_row(std::vector<Item>& items, int id);
    void profile_auto_rows(std::vector<Item>& items, int id);
    void profiles_page(std::vector<Item>& items);
    void profile_rows(std::vector<Item>& items, int id);
    // controller_theme.cpp
    std::optional<DayNight> day_night(const std::string& section) const;  // the times of the night light or the theme
    int day_time(const std::string& section, const std::string& key) const;
    std::int64_t apply_appearance();
    std::int64_t apply_theme(const std::optional<DayNight>& phase);  // seconds until it wants to look again
    std::int64_t theme_notice(const DayNight& phase);               // the same, for the notice before a change
    bool light_bar(bool light) const;                               // of the taskbar and Start under that theme
    void postpone_theme();
    void show_theme(bool light);
    void toggle_theme();
    bool night_follows() const;
    void skip_tonight();
    NightSkip night_skip() const;
    bool night_skipped() const;
    void skip_night(bool skip);
    void toggle_night();
    std::int64_t apply_brightness();
    void choose_place(const Place& place);
    void remove_location();
    void apply_language();
    void on_search(std::unique_ptr<SearchResult> result);

    // controller_events.cpp: keys, lock, sun and location
    void start_events();
    void stop_events();
    bool handle_event(UINT message, WPARAM wparam, LPARAM lparam);
    void apply_key_settings();
    void on_brightness_key(int direction);
    void step_levels(int change);
    std::vector<std::wstring> power_targets() const;
    std::vector<std::wstring> key_targets() const;    // for the power key: all, until some are chosen
    void off_key_rows(std::vector<Item>& items);
    void on_lock(bool locked);
    std::optional<Position> position() const;
    std::optional<SunState> current_sun() const;
    void run_schedule();
    // controller_schedule.cpp
    bool schedule_on() const;
    std::optional<SchedulePlace> schedule_place() const;
    void apply_entry(const ScheduleEntry& entry, std::int64_t since);
    void step_ramp();
    std::int64_t step_slow();  // returns the seconds until the next step
    void stop_slow();
    int gradual_minutes() const;  // 0: at once or within seconds
    void cancel_ramp();
    std::optional<ScheduleNow> schedule_state(const std::vector<ScheduleEntry>& entries) const;
    std::optional<int> event_minute(SunEvent event) const;  // today's time, offsets included
    std::int64_t midnight() const;  // the last one, Unix seconds
    void schedule_edited();         // the brightness stays until the next time comes
    void show_entry_level(int id);
    // The schedule waits: 0 it runs, then for an hour, three, until the morning, until resumed.
    void hold_schedule(int choice);
    void end_hold();  // without looking what fell due
    std::wstring hold_text() const;
    std::vector<std::wstring> hold_options() const;
    HMENU hold_menu(UINT first_command) const;
    std::wstring schedule_summary() const;
    void entry_rows(std::vector<Item>& items);
    void location_rows(std::vector<Item>& items);
    void on_panel_level(int percent);
    void watch_panel();
    void request_location();
    void on_location_access(bool allowed);
    void on_location(std::unique_ptr<Position> found);

    HINSTANCE instance_;
    HWND window_;
    Settings settings_;
    bool linked_ = false;
    Snapshot state_;
    std::map<std::wstring, int> shades_;  // by monitor, above 0 only; gone when Monilux ends
    std::map<std::wstring, int> software_levels_;  // of monitors that cannot be asked
    Shades layers_;
    RefreshGate gate_;
    ULONGLONG synced_at_ = 0;  // when state_ was last known to be true
    int wheel_delta_ = 0;
    int key_change_ = 0;  // percent, by keys, until the monitors have been read
    ULONGLONG flyout_closed_at_ = 0;
    HICON icon_ = nullptr;
    struct PictureFor {
        bool light = false;
        std::wstring monitor;
    } picture_for_;          // the wallpaper being chosen in a dialog
    int gallery_kind_ = 0;   // the open category
    std::map<std::string, bool> theme_tabs_;  // by card, whether the light one is open
    std::optional<Hue> accent_hue_;           // of the own colour: grey and black would lose it
    std::optional<unsigned> accent_was_;      // when its field was opened
    bool accent_moves_ = false;               // under the hand, not in Windows yet
    // Given back a moment ago, perhaps not yet in place: turned on again it is this that was there.
    struct GivenBack {
        std::wstring state;
        ULONGLONG at = 0;
        bool recent() const { return !state.empty() && GetTickCount64() - at < 10'000; }
    } accent_back_, pointers_back_;
    bool accent_waits_ = false;               // for a wallpaper to take it from
    std::map<std::wstring, HICON> previews_;  // of wallpapers, while the settings are open
    std::map<std::wstring, ProgramFace> faces_;  // by file name, in small letters
    std::array<HICON, kTrayStyles> tray_pictures_{};  // on the General page
    TrayLook look_;              // what the tray shows now
    int target_step_ = 5;
    int shown_level_ = -1;       // level behind the icon, -1 before the first reading
    int pulse_frame_ = 0;
    Tray tray_;
    TrayTip wheel_tip_;          // instead of the tooltip of Windows while the wheel turns
    std::wstring tip_;           // what its tooltip says
    bool locked_ = false;
    // A monitor that is off can drop out of the list: remember what was switched.
    std::vector<std::wstring> switched_, all_switched_;
    std::map<std::wstring, std::uint32_t> off_values_;  // what switches each monitor off
    std::wstring trial_monitor_;           // full off is, or was, tried on this one
    std::string trial_status_;             // a string key
    bool trying_ = false, trial_full_ = false;
    std::map<int, std::size_t> next_step_;  // shortcuts that do one step at a time
    std::wstring code_status_, code_row_;   // what became of a tried code, and beside which row
    bool paused_ = false;  // the schedule
    int hold_choice_ = 0;
    std::int64_t paused_until_ = 0;  // 0: until resumed or Monilux starts again
    bool watching_panel_ = false;
    ULONGLONG panel_written_at_ = 0;  // our own panel writes come back as events
    int held_direction_ = 0;
    int repeats_ = 0;
    std::unique_ptr<Keys> keys_;
    std::jthread searching_;
    std::vector<Place> places_;
    std::wstring search_text_;
    std::string search_status_;  // a string key, empty when there is nothing to say
    bool search_busy_ = false;
    std::vector<MonitorDetails> details_;
    std::set<std::wstring> input_moved_;  // monitors whose input was changed a moment ago
    int input_checks_ = 0;
    std::vector<std::wstring> expanded_;  // monitors with their further sliders in the flyout
    bool details_requested_ = false;
    bool details_ready_ = false;  // the answer is in, even if it is empty
    bool colours_asked_ = false, details_have_colours_ = false;  // read only for the night light
    std::map<std::wstring, int> warmed_;  // monitors made warmer, and how much
    bool preview_warmth_ = false;
    bool night_button_ = false;  // was just used: stays until the panel closes
    std::map<std::string, int> times_refused_;  // a start of day or night that is the other one's
    int details_reads_ = 0;       // some monitors only answer the second time
    // The last reset to factory values: what it is about, what became of it, what was there.
    std::wstring factory_monitor_;
    std::string factory_status_;  // a string key, empty when there is nothing to say
    bool factory_busy_ = false;
    std::optional<ProfileMonitor> before_factory_;
    LevelRange before_factory_range_;
    bool single_opened_ = false;  // the only monitor's card was opened for the user once
    struct Ramp {
        std::wstring id;
        int from = 0, to = 0;
    };
    std::vector<Ramp> ramp_;     // a gradual change under way
    struct Slow {
        std::wstring id;
        int from = 0, to = 0, last = 0;
    };
    std::vector<Slow> slow_;  // a change of the schedule that takes minutes
    std::vector<Slow> present_levels_;  // from: to give back, last: what it was raised to
    bool presenting_ = false, focus_after_present_ = false;
    std::int64_t slow_start_ = 0, slow_end_ = 0;
    int slow_common_ = -1;
    bool schedule_at_once_ = false;  // its settings were just changed: seen without waiting
    int ramp_step_ = 0, ramp_common_ = 0;  // common: for the panel, -1 to leave it
    std::set<std::wstring> open_;  // sections that are unfolded
    std::jthread locating_;
    std::jthread checking_thread_;
    bool checking_ = false, dimmed_ = false;
    std::int64_t theme_postponed_ = 0, theme_change_ = 0, theme_noticed_ = 0;  // Unix seconds: until when, the coming one, the one told about
    bool theme_notice_ = false;   // the last notice was about the theme
    bool theme_at_once_ = false;  // chosen by hand: no condition makes it wait
    bool update_notice_ = false;  // the last notice was about a new version
    std::string update_status_;  // a string key, empty when there is nothing to say
    bool asked_by_hand_ = false;
    int installing_ = -1;  // like WPARAM of kInstallMessage; -1 while nothing is
    std::string newer_;          // version of a newer release
    std::string asked_;          // the one the Store is being asked for
    std::vector<std::pair<std::wstring, int>> before_idle_;
    std::vector<std::wstring> idle_off_;     // turned off some time after the dimming
    std::vector<std::wstring> woken_;        // and since on again: they may need a moment to answer
    bool blank_ = false;                     // every screen is black or off
    bool awake_ = false;                     // the screens are kept on
    bool screens_on_ = true;
    bool woke_at_start_ = false;
    std::unique_ptr<SoundWatch> sound_watch_;  // only while the settings are open
    std::unique_ptr<SoundShare> sound_share_;  // only while the monitors play together
    std::vector<std::pair<std::wstring, int>> before_hand_;  // the levels undo gives back
    ULONGLONG hand_at_ = 0;
    std::wstring pair_first_;                // marked in the panel, waits for the second one
    bool match_failed_ = false;              // a slider stood at an end
    std::uint32_t screen_timeout_ = 0;       // seconds; known only while it matters
    ULONGLONG kept_on_at_ = 0;
    // What was there before a profile that is only for a while.
    struct Held {
        std::vector<std::pair<std::wstring, ProfileMonitor>> monitors;
        std::optional<bool> night, light;
        std::vector<std::wstring> off;  // switched off by the profile before
        bool here_only = false;  // of one screen: the common level was not touched
    };
    std::optional<Held> held_;
    std::optional<Held> before_profile_;  // the same for the one in use that stays, while active_profile_ is set
    void give_back(const Held& held);
    std::vector<std::wstring> profile_off_;  // monitors a profile switched off
    int active_profile_ = 0;                 // 0 after any change by hand or by the schedule
    int app_profile_ = 0;                    // brought up by the program in front
    std::vector<std::wstring> app_screens_;  // it changes only these; empty: all
    bool on_battery_ = false, battery_wanted_ = false;  // wanted: until something else is chosen by hand
    int battery_profile_ = 0;                // in force, or on its way, because of the battery
    double light_lux_ = 0;
    int light_level_ = -1, light_target_ = -1;  // last set by the room's light, and what it asks for
    bool transferring_ = false;              // a file dialog is open
    std::wstring transfer_row_;              // where the last one reported to
    std::string transfer_status_;            // a string key
    std::wstring undo_row_;                  // under which row the backup is offered; empty: nowhere
    bool backed_up_ = false;
    std::wstring transfer_path_;             // the file that was saved
    int pending_profile_ = 0;                // waiting for fresh values before it is applied
    bool pending_hold_ = false;
    bool focus_after_unlock_ = false;
    bool focus_ = false;                     // only the screen in use stays bright
    std::wstring focused_;
    std::vector<std::pair<std::wstring, int>> before_focus_;
    MonitorService monitors_;
    Flyout flyout_;
    SettingsWindow settings_window_;
    WelcomeWindow welcome_;
};

}  // namespace monilux
