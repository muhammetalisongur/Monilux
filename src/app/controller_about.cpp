// The About page: the version, looking for a newer one, and starting over.
#include "app/controller.h"

#include <shellapi.h>

#include <chrono>

#include "app/language.h"
#include "core/event_log.h"
#include "core/profiles.h"
#include "core/version.h"
#include "platform/http.h"
#include "platform/package.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr wchar_t kApiHost[] = L"api.github.com";
constexpr wchar_t kApiPath[] = L"/repos/muhammetalisongur/Monilux/releases/latest";
constexpr wchar_t kReleasesPage[] = L"https://github.com/muhammetalisongur/Monilux/releases/latest";

Item make(Item::Kind kind, const wchar_t* id, std::wstring label = {}) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

std::int64_t today() {
    return std::chrono::duration_cast<std::chrono::hours>(std::chrono::system_clock::now().time_since_epoch()).count() / 24;
}

}  // namespace

// Only on request, or once a day when the user turned that on.
void Controller::check_updates() {
    if (checking_) return;
    checking_ = true;
    update_status_ = "searching";
    checking_thread_ = std::jthread([window = window_] {
        const auto body = https_get(kApiHost, kApiPath);
        auto found = std::make_unique<std::string>(body ? release_version(*body).value_or("") : "");
        if (PostMessageW(window, kUpdateMessage, 0, reinterpret_cast<LPARAM>(found.get()))) found.release();
    });
    settings_window_.refresh();
}

void Controller::daily_update_check() {
    if (is_packaged() || !settings_.get_int("update", "auto", 0)) return;  // the Store brings its own updates
    if (settings_.get_int("update", "day", 0) == today()) return;
    store("update", "day", std::to_string(today()));
    check_updates();
}

void Controller::on_update(std::unique_ptr<std::string> found) {
    checking_ = false;
    log_event("update check: " + (found->empty() ? "no answer" : *found));
    newer_ = newer_version(*found, narrow(MONILUX_VERSION_W)) ? *found : "";
    update_status_ = found->empty() ? "update_failed" : newer_.empty() ? "update_none" : "";
    if (!newer_.empty()) tray_.notify(tr("update_found") + L" " + widen(newer_));
    settings_window_.refresh();
}

// The old file is kept beside the new one.
void Controller::reset_settings() {
    Settings fresh;
    fresh.set("general", "welcomed", "1");
    fresh.set("schedule", "entries", "none");
    replace_settings(fresh);
}

void Controller::replace_settings(const Settings& next) {
    end_idle();
    // Whatever a feature is holding is given back first.
    set_presenting(false);
    if (focus_) set_focus_mode(false);
    battery_wanted_ = false;
    restore_held();
    wake_profile_screens();
    backup_settings();
    settings_ = next;
    save_settings(settings_);
    record_events();
    cancel_ramp();
    linked_ = settings_.get_int("flyout", "linked", 0) != 0;
    end_hold();
    shades_.clear();
    apply_language();
    apply_monitor_settings();
    battery_wanted_ = on_battery_;
    features_changed();
    arm_break();
    arm_idle();
    update_awake();
    update_icon();
    details_requested_ = false;  // what the monitors can do was forgotten too
    load_details();
}

void Controller::update_rows(std::vector<Item>& items) {
    Item check = make(Item::Kind::action, L"update.check", tr("update_check"));
    check.button = tr("check");
    check.icon = L'\uE895';
    check.quiet = true;
    if (!update_status_.empty()) check.detail = tr(update_status_.c_str());
    check.clicked = [this] { check_updates(); };
    if (!newer_.empty()) {
        check.detail = tr("update_found") + L" " + widen(newer_);
        check.button = tr("download");
        check.quiet = false;
        check.clicked = [] { ShellExecuteW(nullptr, L"open", kReleasesPage, nullptr, nullptr, SW_SHOWNORMAL); };
    }
    items.push_back(check);
    Item automatic = toggle(L"update.auto", "update_auto", "update", "auto", false, [this] { daily_update_check(); });
    automatic.joined = true;
    automatic.detail = tr("update_auto_detail");
    items.push_back(automatic);
}

void Controller::about_page(std::vector<Item>& items) {
    items.push_back(make(Item::Kind::heading, L"h.about", L"Monilux " MONILUX_VERSION_W));
    items.push_back(make(Item::Kind::note, L"about", tr("about_text")));
    items.push_back(make(Item::Kind::note, L"license", tr("license")));
    items.push_back(make(Item::Kind::note, L"privacy", tr("privacy")));

    if (!is_packaged()) update_rows(items);
    project_rows(items);

    Item welcome = make(Item::Kind::action, L"about.welcome", tr("welcome_again"));
    welcome.button = tr("show");
    welcome.icon = L'\uE8BC';
    welcome.quiet = true;
    welcome.clicked = [this] { show_welcome(); };
    items.push_back(welcome);

    transfer_rows(items);
    diagnostic_rows(items);

    Item reset = make(Item::Kind::action, L"about.reset", tr("reset"));
    reset.detail = tr("reset_detail");
    reset.button = tr("reset_button");
    reset.quiet = true;
    reset.icon = L'\uE777';
    reset.clicked = [this] { ask_reset(); };
    items.push_back(reset);
}

// Says what every part goes back to before it happens.
void Controller::ask_reset() {
    const auto count = [](std::size_t number) { return std::to_wstring(number); };
    std::size_t parts = 0, saved = 0, named = 0;
    for (const FeatureInfo& info : all_features()) parts += has(info.feature);
    for (const int id : profile_ids(settings_)) saved += profile_saved(id);
    for (const MonitorState& monitor : state_.monitors) named += !settings_.get(monitor_section(monitor.id), "name").empty();
    std::wstring language = tr("language_system");
    for (const auto& known : languages()) {
        if (known.tag == settings_.get("general", "language")) language = known.name;
    }
    Question question;
    question.title = tr("reset_ask");
    question.text = tr("ask_changes");
    std::size_t keys = shortcuts(settings_).size();
    for (const char* key : {"up", "down", "toggle", "focus"}) keys += !settings_.get("keys", key).empty();
    question.lines = {
        {tr("language"), language, tr("language_system")},
        {tr("page_features"), count(parts) + L" / " + count(all_features().size()), tr("state_all_on")},
        {tr("page_sun"), schedule_on() ? count(schedule_entries(settings_).size()) : tr("state_off"), tr("state_off")},
    };
    if (saved) question.lines.push_back({tr("page_profiles"), count(saved), tr("state_removed")});
    if (keys) question.lines.push_back({tr("shortcuts"), count(keys), tr("state_removed")});
    if (named) question.lines.push_back({tr("page_monitors"), count(named), tr("state_names")});
    question.note = tr("reset_note");
    question.confirm = tr("reset_button");
    question.confirmed = [this] { reset_settings(); };
    settings_window_.ask(std::move(question));
}

}  // namespace monilux
