// Settings to a file and back, for a new computer or to try something out.
#include "app/controller.h"

#include <algorithm>
#include <utility>

#include "app/language.h"
#include "core/transfer.h"
#include "platform/files.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr const wchar_t* kUndoRows[] = {L"settings.import", L"about.reset"};  // where the backup can be offered

}  // namespace

void Controller::transfer_rows(std::vector<Item>& items) {
    const auto row = [&](const wchar_t* id, const char* label, const char* detail, const char* button, wchar_t icon, WPARAM job) {
        Item item;
        item.kind = Item::Kind::action;
        item.id = id;
        item.label = tr(label);
        item.detail = transfer_row_ == id ? transfer_text() : tr(detail);
        item.button = tr(button);
        item.icon = icon;
        item.quiet = true;
        // Posted: the dialog runs until it is closed, and the row may be gone by then.
        item.clicked = [this, job] { PostMessageW(window_, kTransferMessage, job, 0); };
        items.push_back(item);
    };
    row(L"settings.export", "export", "export_detail", "save", L'\uE74E', 0);
    row(L"settings.import", "import", "import_detail", "choose", L'\uE8E5', 1);
    undo_row(items, L"settings.import");

    Item reset;
    reset.kind = Item::Kind::action;
    reset.id = L"about.reset";
    reset.label = tr("reset");
    reset.detail = transfer_row_ == reset.id ? transfer_text() : tr("reset_detail");
    reset.button = tr("reset_button");
    reset.quiet = reset.removes = true;
    reset.icon = L'\uE777';
    reset.clicked = [this] { ask_reset(); };
    items.push_back(reset);
    undo_row(items, L"about.reset");
}

// Says where the file went.
std::wstring Controller::transfer_text() const {
    return tr(transfer_status_.c_str()) + (transfer_status_ == "export_done" ? L": " + transfer_path_ : L"");
}

void Controller::replaced(const wchar_t* row, const char* status) {
    transfer_row_ = row;
    transfer_status_ = status;
    offer_undo(backed_up_ ? row : L"");
    settings_window_.refresh();
}

// Until it is used or the computer restarts; closing Monilux or an update does not take it away.
void Controller::offer_undo(const std::wstring& row) {
    undo_row_ = row;
    for (const wchar_t* known : kUndoRows) set_session_mark(known, row == known);
}

void Controller::recall_undo() {
    for (const wchar_t* known : kUndoRows) {
        if (session_mark(known) && load_backup()) undo_row_ = known;
    }
}

void Controller::undo_row(std::vector<Item>& items, const wchar_t* row) {
    if (undo_row_ != row) return;
    Item undo;
    undo.kind = Item::Kind::action;
    undo.id = L"settings.undo";
    undo.label = tr("settings_undo");
    undo.detail = tr("settings_undo_detail");
    undo.button = tr("undo");
    undo.quiet = true;
    undo.joined = true;
    undo.clicked = [this] { ask_undo(); };
    items.push_back(undo);
}

void Controller::ask_undo() {
    auto backup = load_backup();
    if (!backup) return undo_replacing();  // says that it failed
    revive_backup(*backup, settings_);
    Question question = replacing_question(*backup);
    question.title = tr("settings_undo_ask");
    question.note = tr("settings_undo_note");
    question.confirm = tr("undo");
    question.confirmed = [this] { undo_replacing(); };
    settings_window_.ask(std::move(question));
}

void Controller::undo_replacing() {
    transfer_row_ = undo_row_;
    offer_undo(L"");
    transfer_status_ = "undo_failed";
    if (auto backup = load_backup()) {
        revive_backup(*backup, settings_);
        replace_settings(*backup);
        transfer_status_ = "undo_done";
    }
    settings_window_.refresh();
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
        const std::wstring path = ask_file_to_save(settings_window_.handle(), FileUse::settings, L"Monilux.ini");
        transfer_path_ = path;
        if (path.empty()) transferring_ = false;
        else done(write_file(path, export_settings(settings_)) ? "export_done" : "export_failed");
        return;
    }
    const std::wstring path = ask_file_to_open(settings_window_.handle(), FileUse::settings);
    transferring_ = false;
    if (path.empty()) return;
    const auto text = read_small_file(path);
    auto next = text ? import_settings(*text) : std::nullopt;
    if (!next) return done("import_failed");
    std::vector<std::string> connected;
    for (const MonitorState& monitor : state_.monitors) connected.push_back(narrow(monitor.id));
    adapt_monitors(*next, connected);
    keep_own_choices(*next, settings_);
    if (!settings_differ(settings_, *next)) return done("import_same");
    transfer_row_.clear();
    ask_import(std::move(*next));
}

Question Controller::replacing_question(const Settings& next) const {
    const auto language = [](const Settings& from) {
        const std::string tag = language_for(from.get("general", "language"));
        for (const auto& known : languages()) {
            if (known.tag == tag) return known.name;
        }
        return widen(tag);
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
    question.lines = {
        {tr("language"), language(settings_), language(next)},
        {tr("page_features"), features(settings_), features(next)},
        {tr("schedule_auto"), schedule(settings_), schedule(next)},
        {tr("page_profiles"), profiles(settings_), profiles(next)},
        {tr("shortcuts"), keys(settings_), keys(next)},
    };
    // Only what really changes. The rest has no line of its own: that there is more is said, not hidden.
    std::erase_if(question.lines, [](const auto& line) { return line.before == line.after; });
    question.text = tr(question.lines.empty() ? "ask_details" : "ask_changes");
    return question;
}

void Controller::ask_import(Settings next) {
    Question question = replacing_question(next);
    question.title = tr("import_ask");
    question.note = tr("import_note");
    question.confirm = tr("import_button");
    question.confirmed = [this, next = std::move(next)] {
        replace_settings(next);
        replaced(L"settings.import", "import_done");
    };
    settings_window_.ask(std::move(question));
}

}  // namespace monilux
