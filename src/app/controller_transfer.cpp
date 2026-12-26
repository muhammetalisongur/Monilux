// Settings to a file and back, for a new computer or to try something out.
#include "app/controller.h"

#include <algorithm>
#include <utility>

#include "app/language.h"
#include "core/transfer.h"
#include "platform/files.h"
#include "platform/system.h"

namespace monilux {

void Controller::transfer_rows(std::vector<Item>& items) {
    const auto row = [&](const wchar_t* id, const char* label, const char* detail, const char* button, wchar_t icon, WPARAM job) {
        Item item;
        item.kind = Item::Kind::action;
        item.id = id;
        item.label = tr(label);
        item.detail = tr(transfer_row_ == id ? transfer_status_.c_str() : detail);
        item.button = tr(button);
        item.icon = icon;
        item.quiet = true;
        // Posted: the dialog runs until it is closed, and the row may be gone by then.
        item.clicked = [this, job] { PostMessageW(window_, kTransferMessage, job, 0); };
        items.push_back(item);
    };
    row(L"settings.export", "export", "export_detail", "save", L'\uE74E', 0);
    row(L"settings.import", "import", "import_detail", "choose", L'\uE8E5', 1);
}

void Controller::transfer(bool import) {
    if (std::exchange(transferring_, true)) return;
    const auto done = [&](const char* status) {
        transferring_ = false;
        transfer_row_ = import ? L"settings.import" : L"settings.export";
        transfer_status_ = status;
        settings_window_.refresh();
    };
    if (!import) {
        const std::wstring path = ask_file_to_save(settings_window_.handle(), L"Monilux.ini");
        if (path.empty()) transferring_ = false;
        else done(write_file(path, export_settings(settings_)) ? "export_done" : "export_failed");
        return;
    }
    const std::wstring path = ask_file_to_open(settings_window_.handle());
    transferring_ = false;
    if (path.empty()) return;
    const auto text = read_small_file(path);
    auto next = text ? import_settings(*text) : std::nullopt;
    if (!next) return done("import_failed");
    std::vector<std::string> connected;
    for (const MonitorState& monitor : state_.monitors) connected.push_back(narrow(monitor.id));
    adapt_monitors(*next, connected);
    keep_own_choices(*next, settings_);
    transfer_row_.clear();
    ask_import(std::move(*next));
}

void Controller::ask_import(Settings next) {
    const auto language = [](const Settings& from) {
        for (const auto& known : languages()) {
            if (known.tag == from.get("general", "language")) return known.name;
        }
        return tr("language_system");
    };
    const auto features = [](const Settings& from) {
        const auto all = all_features();
        const auto on = std::count_if(all.begin(), all.end(), [&](const FeatureInfo& info) { return feature_on(from, info.feature); });
        return std::to_wstring(on) + L" / " + std::to_wstring(all.size());
    };
    const auto schedule = [](const Settings& from) {
        return from.get_int("schedule", "enabled", 0) ? std::to_wstring(schedule_entries(from).size()) : tr("state_off");
    };
    const auto profiles = [](const Settings& from) {
        const auto ids = profile_ids(from);
        return std::to_wstring(std::count_if(ids.begin(), ids.end(), [&](int id) { return profile_has_content(from, id); }));
    };
    const auto keys = [](const Settings& from) {
        std::size_t count = shortcuts(from).size();
        for (const char* key : {"up", "down", "toggle", "focus"}) count += !from.get("keys", key).empty();
        return std::to_wstring(count);
    };
    Question question;
    question.title = tr("import_ask");
    question.text = tr("ask_changes");
    question.lines = {
        {tr("language"), language(settings_), language(next)},
        {tr("page_features"), features(settings_), features(next)},
        {tr("page_sun"), schedule(settings_), schedule(next)},
        {tr("page_profiles"), profiles(settings_), profiles(next)},
        {tr("shortcuts"), keys(settings_), keys(next)},
    };
    // Only what really changes, unless it is all the same.
    auto changed = question.lines;
    std::erase_if(changed, [](const auto& line) { return line.before == line.after; });
    if (!changed.empty()) question.lines = std::move(changed);
    question.note = tr("import_note");
    question.confirm = tr("import_button");
    question.confirmed = [this, next = std::move(next)] { replace_settings(next); };
    settings_window_.ask(std::move(question));
}

}  // namespace monilux
