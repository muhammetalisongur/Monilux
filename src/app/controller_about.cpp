// The About page: the version, looking for a newer one, and starting over.
#include "app/controller.h"

#include <shellapi.h>

#include <chrono>

#include "app/language.h"
#include "core/version.h"
#include "platform/http.h"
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
    if (!settings_.get_int("update", "auto", 0)) return;
    if (settings_.get_int("update", "day", 0) == today()) return;
    store("update", "day", std::to_string(today()));
    check_updates();
}

void Controller::on_update(std::unique_ptr<std::string> found) {
    checking_ = false;
    newer_ = newer_version(*found, narrow(MONILUX_VERSION_W)) ? *found : "";
    update_status_ = found->empty() ? "update_failed" : newer_.empty() ? "update_none" : "";
    if (!newer_.empty()) tray_.notify(tr("update_found") + L" " + widen(newer_));
    settings_window_.refresh();
}

// The old file is kept beside the new one.
void Controller::reset_settings() {
    backup_settings();
    settings_ = Settings{};
    settings_.set("general", "welcomed", "1");
    settings_.set("schedule", "entries", "none");
    save_settings(settings_);
    cancel_ramp();
    linked_ = false;
    apply_language();
    apply_key_settings();
    apply_monitor_settings();
    arm_idle();
    update_icon();
    refresh();
    run_schedule();
}

void Controller::about_page(std::vector<Item>& items) {
    items.push_back(make(Item::Kind::heading, L"h.about", L"Monilux " MONILUX_VERSION_W));
    items.push_back(make(Item::Kind::note, L"about", tr("about_text")));
    items.push_back(make(Item::Kind::note, L"license", tr("license")));
    items.push_back(make(Item::Kind::note, L"privacy", tr("privacy")));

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

    Item welcome = make(Item::Kind::action, L"about.welcome", tr("welcome_again"));
    welcome.button = tr("show");
    welcome.icon = L'\uE8BC';
    welcome.quiet = true;
    welcome.clicked = [this] { show_welcome(); };
    items.push_back(welcome);

    // Asks once more before it does anything.
    Item reset = make(Item::Kind::action, L"about.reset", tr("reset"));
    reset.detail = tr(reset_asked_ ? "reset_sure" : "reset_detail");
    reset.button = tr(reset_asked_ ? "reset_yes" : "reset_button");
    reset.quiet = !reset_asked_;
    reset.icon = L'\uE777';
    reset.clicked = [this] {
        if (reset_asked_) reset_settings();
        reset_asked_ = !reset_asked_;
    };
    items.push_back(reset);
}

}  // namespace monilux
