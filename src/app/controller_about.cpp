// The About page: the version, looking for a newer one, and starting over.
#include "app/controller.h"

#include <chrono>
#include <fstream>

#include "app/language.h"
#include "core/event_log.h"
#include "core/percent.h"
#include "core/profiles.h"
#include "core/version.h"
#include "platform/http.h"
#include "platform/installer.h"
#include "platform/links.h"
#include "platform/package.h"
#include "platform/system.h"
#include "../../res/resource.h"

namespace monilux {
namespace {

constexpr wchar_t kApiHost[] = L"api.github.com";
constexpr wchar_t kApiPath[] = L"/repos/muhammetalisongur/Monilux/releases/latest";
constexpr wchar_t kReleasesPage[] = L"https://github.com/muhammetalisongur/Monilux/releases/latest";

constexpr wchar_t kStorePage[] = L"ms-windows-store://pdp/?productid=9NMLFW6JJ0Q7";
constexpr wchar_t kFileHost[] = L"github.com";
constexpr wchar_t kFilePath[] = L"/muhammetalisongur/Monilux/releases/download/v";
constexpr wchar_t kLicensePage[] = L"https://github.com/muhammetalisongur/Monilux/blob/main/LICENSE";
constexpr wchar_t kPrivacyPage[] = L"https://github.com/muhammetalisongur/Monilux/blob/main/docs/privacy.md";
constexpr wchar_t kMapPage[] = L"https://www.openstreetmap.org/copyright";
constexpr wchar_t kProjectPage[] = L"https://github.com/muhammetalisongur/Monilux";
constexpr wchar_t kTranslatePage[] = L"https://github.com/muhammetalisongur/Monilux/blob/main/CONTRIBUTING.md#translations";
constexpr wchar_t kSponsorPage[] = L"https://github.com/sponsors/muhammetalisongur";
constexpr std::size_t kSetupLimit = 64 * 1024 * 1024;
constexpr int kInstalling = 101, kInstallFailed = 102;

// Downloads the newest setup program, checks it against the hash GitHub gives for it and runs it.
// False if it could not be done, or if it ended without having replaced this program.
bool fetch_and_install(const std::stop_token& stop, const std::wstring& language, const std::function<void(int)>& tell) {
    const auto body = https_get(kApiHost, kApiPath);
    const auto version = body ? release_version(*body) : std::nullopt;
    if (!version || !newer_version(*version, narrow(MONILUX_VERSION_W))) return false;
    const std::string file = "Monilux-" + *version + "-setup.exe";
    const auto hash = release_sha256(*body, file);
    if (!hash) return false;
    int told = 0;
    const auto setup = https_get(kFileHost, kFilePath + widen(*version + "/" + file), kSetupLimit, [&](int percent) {
        if (percent != told) tell(told = percent);
        return !stop.stop_requested();
    });
    if (!setup || !has_sha256(*setup, *hash)) return false;
    const auto path = setup_file();
    if (path.empty()) return false;
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(setup->data(), static_cast<std::streamsize>(setup->size()));
        if (!out.flush()) return false;
    }
    tell(kInstalling);
    const HANDLE process = start_setup(path, language);
    if (!process) return false;
    // It closes this program; coming to its end here means that it was given up.
    while (WaitForSingleObject(process, 200) == WAIT_TIMEOUT && !stop.stop_requested()) {}
    CloseHandle(process);
    return false;
}

Item make(Item::Kind kind, const wchar_t* id, std::wstring label = {}) {
    Item item;
    item.kind = kind;
    item.id = id;
    item.label = std::move(label);
    return item;
}

// From the first release to the year this program was built in.
std::wstring copyright() {
    constexpr std::string_view built = __DATE__;  // "Dec 29 2026"
    const std::string year(built.substr(built.size() - 4));
    return L"\u00A9 2026" + (year == "2026" ? L"" : L"\u2013" + widen(year)) + L" Muhammet Ali Songur";
}

std::int64_t today() {
    return std::chrono::duration_cast<std::chrono::hours>(std::chrono::system_clock::now().time_since_epoch()).count() / 24;
}

}  // namespace

// On request, and once a day unless the user turned that off.
void Controller::check_updates(bool by_hand) {
    if (checking_ || installing_ >= 0) return;
    checking_ = true;
    asked_by_hand_ = by_hand;
    update_status_ = "searching";
    checking_thread_ = std::jthread([window = window_] {
        const auto body = https_get(kApiHost, kApiPath);
        auto found = std::make_unique<std::string>(body ? release_version(*body).value_or("") : "");
        if (PostMessageW(window, kUpdateMessage, 0, reinterpret_cast<LPARAM>(found.get()))) found.release();
    });
    settings_window_.refresh();
}

void Controller::daily_update_check() {
    if (!settings_.get_int("update", "auto", 1)) return;
    if (settings_.get_int("update", "day", 0) == today()) return;
    store("update", "day", std::to_string(today()));
    check_updates(false);
}

// Found earlier and still not installed: it stays on offer after a restart, without a notice.
void Controller::recall_update() {
    const std::string found = settings_.get("update", "found");
    if (newer_version(found, narrow(MONILUX_VERSION_W))) newer_ = found;
    // The first start after an update shows, where it was asked for, that it is done.
    const std::string installed = settings_.get("update", "installing");
    if (installed.empty()) return;
    store("update", "installing", "");
    std::error_code error;
    std::filesystem::remove(setup_file(), error);
    if (installed != narrow(MONILUX_VERSION_W)) return;
    PostMessageW(window_, kOpenSettingsMessage, 1, 0);
}

void Controller::show_updated() {
    update_status_ = "update_done";
    SetTimer(window_, kUpdatedTimer, 6000, nullptr);  // then the button is there again
    open_about();
}

void Controller::install_update() {
    if (checking_ || installing_ >= 0) return;
    // A package is replaced by the Store; where that cannot be done from here, its page opens.
    if (is_packaged() && !install_store_update(window_, kInstallMessage)) return open_link(kStorePage);
    installing_ = 0;
    update_status_.clear();
    store("update", "installing", newer_);
    if (is_packaged()) return settings_window_.refresh();
    checking_thread_ = std::jthread([window = window_, language = widen(current_language())](const std::stop_token& stop) {
        const auto tell = [window](int state) { PostMessageW(window, kInstallMessage, static_cast<WPARAM>(state), 0); };
        if (!fetch_and_install(stop, language, tell) && !stop.stop_requested()) tell(kInstallFailed);
    });
    settings_window_.refresh();
}

void Controller::on_install(int state) {
    installing_ = state;
    if (state == kInstallFailed) {
        installing_ = -1;
        update_status_ = "update_broken";
        store("update", "installing", "");
    }
    settings_window_.refresh();
}

void Controller::on_update(std::unique_ptr<std::string> found) {
    log_event("update check: " + (found->empty() ? "no answer" : *found));
    // The Store may take some days longer than the release: a package waits for it.
    asked_ = *found;
    if (is_packaged() && newer_version(*found, narrow(MONILUX_VERSION_W)) && ask_store_update(window_, kStoreMessage)) return;
    finish_update(*found);
}

void Controller::finish_update(const std::string& answer) {
    const std::string* found = &answer;
    checking_ = false;
    update_status_ = found->empty() ? "update_failed" : "";
    if (!found->empty()) {
        newer_ = newer_version(*found, narrow(MONILUX_VERSION_W)) ? *found : "";
        if (newer_.empty()) update_status_ = "update_none";
        store("update", "found", newer_);
    }
    // One notice for each version; whoever asked by hand sees the answer where they asked.
    if (!found->empty() && !newer_.empty() && settings_.get("update", "told") != newer_) {
        store("update", "told", newer_);
        if (!asked_by_hand_) {
            tray_.notify(tr("update_found") + L" " + widen(newer_) + L"\n" + tr("update_click"));
            update_notice_ = true;
            theme_notice_ = false;
        }
    }
    flyout_.update(rows(), linked());
    settings_window_.refresh();
}

// The old file is kept beside the new one.
void Controller::reset_settings() {
    Settings fresh;
    fresh.set("general", "welcomed", "1");
    fresh.set("schedule", "entries", "none");
    replace_settings(fresh);
    replaced(L"about.reset", "reset_done");
}

void Controller::replace_settings(const Settings& next) {
    end_idle();
    // Whatever a feature is holding is given back first.
    set_presenting(false);
    if (focus_) set_focus_mode(false);
    battery_wanted_ = false;
    restore_held();
    wake_profile_screens();
    give_colours_back();
    give_back_looks();
    backed_up_ = backup_settings();
    settings_ = next;
    migrate_wallpaper(settings_);
    migrate_looks(settings_);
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

// Another notice may be the one that was clicked.
void Controller::open_notice() {
    if (std::exchange(theme_notice_, false)) return postpone_theme();
    if (std::exchange(update_notice_, false)) open_about();
}

void Controller::update_rows(std::vector<Item>& items) {
    Item check = make(Item::Kind::action, L"update.check", tr("update_check"));
    check.button = tr("check");
    check.icon = L'\uE895';
    check.quiet = true;
    if (!update_status_.empty()) check.detail = tr(update_status_.c_str());
    check.clicked = [this] { check_updates(true); };
    if (update_status_ == "update_done") {
        check.detail = tr("update_found") + L" " MONILUX_VERSION_W;
        check.button = L"\u2713  " + tr("update_done");
        check.done = true;
        check.clicked = {};
    }
    if (!newer_.empty()) {
        if (update_status_ != "update_broken") check.detail = tr("update_found") + L" " + widen(newer_);
        check.quiet = false;
        // A copy that was only unpacked is replaced by its owner.
        const bool own = installed_by_setup() || is_packaged();
        check.button = tr(own ? "update_now" : "download");
        check.clicked = [this, own] { own ? install_update() : open_link(kReleasesPage); };
        if (installing_ >= 0) {
            check.progress = std::min(installing_, 100);
            check.detail = installing_ == kInstalling ? tr("update_installing") : tr("update_loading") + L" " + percent_text(installing_);
            check.button.clear();
            check.clicked = {};
        }
    }
    items.push_back(check);
    Item automatic = toggle(L"update.auto", "update_auto", "update", "auto", true, [this] { daily_update_check(); });
    automatic.joined = true;
    items.push_back(automatic);
}

Item Controller::banner(const wchar_t* id, std::wstring title, std::wstring line) {
    const std::wstring key = L"logo";
    if (!previews_.contains(key)) {
        previews_.emplace(key, static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_MONILUX), IMAGE_ICON, 128, 128, 0)));
    }
    Item item = make(Item::Kind::banner, id, std::move(title));
    item.picture = previews_.at(key);
    item.detail = std::move(line);
    return item;
}

void Controller::support_page(std::vector<Item>& items) {
    items.push_back(banner(L"support", tr("support_title"), tr("about_text")));
    const auto words = [&](const wchar_t* id, std::wstring text) {
        Item item = make(Item::Kind::note, id, std::move(text));
        item.reading = true;
        items.push_back(item);
    };
    words(L"support.text", tr("support_text"));
    words(L"support.more", tr("support_more"));
    const auto way = [&](const wchar_t* id, std::wstring label, std::wstring detail, wchar_t icon, const char* button, const wchar_t* page) {
        Item item = make(Item::Kind::action, id, std::move(label));
        item.detail = std::move(detail);
        item.icon = icon;
        item.button = tr(button);
        item.quiet = page != kSponsorPage;
        item.clicked = [page] { open_link(page); };
        items.push_back(item);
    };
    way(L"support.github", L"GitHub Sponsors", {}, L'\uEB51', "page_support", kSponsorPage);
    way(L"support.star", tr("support_star"), tr("support_star_detail"), L'\uE734', "open_page", kProjectPage);
    way(L"support.translate", tr("support_translate"), tr("support_translate_detail"), L'\uE774', "open_page", kTranslatePage);
    words(L"support.thanks", tr("support_thanks") + L"\nMuhammet Ali Songur");
}

void Controller::about_page(std::vector<Item>& items) {
    items.push_back(banner(L"h.about", L"Monilux " MONILUX_VERSION_W, copyright()));

    update_rows(items);
    project_rows(items);

#ifdef _DEBUG  // to look at it again while working on it
    Item welcome = make(Item::Kind::action, L"about.welcome", tr("welcome_again"));
    welcome.button = tr("show");
    welcome.icon = L'\uE8BC';
    welcome.quiet = true;
    welcome.clicked = [this] { show_welcome(); };
    items.push_back(welcome);
#endif

    diagnostic_rows(items);

    // What is only read once, folded away at the end.
    if (!section(items, L"fold.legal", tr("license"), tr("legal_about"), L'\uE8A5')) return;
    const auto legal = [&](const wchar_t* id, const char* label, const char* detail, const wchar_t* page) {
        Item item = make(Item::Kind::action, id, tr(label));
        if (detail) item.detail = tr(detail);
        item.button = tr("open_page");
        item.quiet = true;
        item.joined = true;
        item.clicked = [page] { open_link(page); };
        items.push_back(item);
    };
    legal(L"license", "license_detail", nullptr, kLicensePage);
    legal(L"privacy", "privacy", "privacy_detail", kPrivacyPage);
    legal(L"maps", "map_data", "map_data_detail", kMapPage);
}

// Says what every part goes back to before it happens.
void Controller::ask_reset() {
    const auto count = [](std::size_t number) { return std::to_wstring(number); };
    std::size_t parts = 0, saved = 0, named = 0;
    for (const FeatureInfo& info : all_features()) parts += has(info.feature);
    for (const int id : profile_ids(settings_)) saved += profile_saved(id);
    for (const MonitorState& monitor : state_.monitors) named += !settings_.get(monitor_section(monitor.id), "name").empty();
    const auto language = [](const std::string& setting) {
        const std::string tag = language_for(setting);
        for (const auto& known : languages()) {
            if (known.tag == tag) return known.name;
        }
        return widen(tag);
    };
    Question question;
    question.title = tr("reset_ask");
    std::size_t keys = shortcuts(settings_).size();
    for (const char* key : {"up", "down", "toggle", "focus"}) keys += !settings_.get("keys", key).empty();
    question.lines = {
        {tr("language"), language(settings_.get("general", "language")), language("")},
        {tr("schedule_auto"), schedule_on() ? count(schedule_entries(settings_).size()) : tr("state_off"), tr("state_off")},
    };
    std::erase_if(question.lines, [](const auto& line) { return line.before == line.after; });
    if (const std::size_t all = all_features().size(); parts != all) {
        question.lines.push_back({tr("page_features"), count(parts) + L" / " + count(all), tr("state_all_on")});
    }
    if (saved) question.lines.push_back({tr("page_profiles"), count(saved), tr("state_removed")});
    if (keys) question.lines.push_back({tr("shortcuts"), count(keys), tr("state_removed")});
    if (named) question.lines.push_back({tr("page_monitors"), count(named), tr("state_names")});
    question.text = tr(question.lines.empty() ? "ask_details" : "ask_changes");
    question.note = tr("reset_note");
    question.confirm = tr("reset_button");
    question.confirmed = [this] { reset_settings(); };
    settings_window_.ask(std::move(question));
}

}  // namespace monilux
