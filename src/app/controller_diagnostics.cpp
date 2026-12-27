// A file that says what Monilux sees and did, for a problem report. Nothing sends it.
#include "app/controller.h"

#include <psapi.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <utility>

#include "app/language.h"
#include "core/event_log.h"
#include "platform/files.h"
#include "platform/light_sensor.h"
#include "platform/package.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr wchar_t kIssuePage[] = L"https://github.com/muhammetalisongur/Monilux/issues/new";
constexpr wchar_t kSourcePage[] = L"https://github.com/muhammetalisongur/Monilux";

std::string yes(bool value) { return value ? "yes" : "no"; }

std::string value_or_none(const std::optional<int>& value) { return value ? std::to_string(*value) : "-"; }

}  // namespace

void Controller::project_rows(std::vector<Item>& items) {
    const auto row = [&](const wchar_t* id, const char* label, std::wstring detail, wchar_t icon, const wchar_t* page) {
        Item item;
        item.kind = Item::Kind::action;
        item.id = id;
        item.label = tr(label);
        item.detail = std::move(detail);
        item.button = tr("open_page");
        item.icon = icon;
        item.quiet = true;
        item.clicked = [page] { ShellExecuteW(nullptr, L"open", page, nullptr, nullptr, SW_SHOWNORMAL); };
        items.push_back(item);
    };
    row(L"about.source", "source_code", std::wstring(kSourcePage).substr(8), L'\uE943', kSourcePage);
    row(L"about.issue", "report_issue", tr("report_issue_detail"), L'\uED15', kIssuePage);
}

void Controller::diagnostic_rows(std::vector<Item>& items) {
    Item record = toggle(L"debug.log", "debug_log", "debug", "log", false, [this] { record_events(); });
    record.detail = tr("debug_log_detail");
    record.icon = L'\uEBE8';
    items.push_back(record);
    Item save;
    save.kind = Item::Kind::action;
    save.id = L"debug.save";
    save.label = tr("debug_save");
    save.detail = tr(transfer_row_ == save.id ? transfer_status_.c_str() : "debug_save_detail");
    save.button = tr("save");
    save.quiet = true;
    save.joined = true;
    save.clicked = [this] { PostMessageW(window_, kTransferMessage, 2, 0); };
    items.push_back(save);
}

void Controller::record_events() {
    const bool on = settings_.get_int("debug", "log", 0) != 0;
    if (on == event_log().on()) return;
    event_log().record(on);
    log_event("recording, Monilux " + narrow(MONILUX_VERSION_W));
}

void Controller::save_diagnostics() {
    if (std::exchange(transferring_, true)) return;
    const std::wstring path = ask_file_to_save(settings_window_.handle(), L"Monilux-diagnostics.txt");
    transferring_ = false;
    if (path.empty()) return;
    transfer_row_ = L"debug.save";
    transfer_status_ = write_file(path, diagnostics()) ? "export_done" : "export_failed";
    settings_window_.refresh();
}

// In English for whoever reads the report.
std::string Controller::diagnostics() const {
    std::string text = "Monilux " + narrow(MONILUX_VERSION_W) + " diagnostics\n\n[system]\n";
    text += "windows=" + windows_version() + "\n";
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb = sizeof(memory);
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory))) {
        text += "private_kb=" + std::to_string(memory.PrivateUsage / 1024) + "\n";
    }
    text += "packaged=" + yes(is_packaged()) + "\n";
    text += "battery=" + yes(has_battery()) + "\nlight_sensor=" + yes(has_light_sensor()) + "\n";
    text += "panel=" + value_or_none(state_.panel) + "\n";
    text += "active_profile=" + std::to_string(active_profile_) + "\nheld=" + yes(held_.has_value()) + "\nfocus=" + yes(focus_) + "\npresenting=" + yes(presenting_) +
            "\nidle_dimmed=" + yes(dimmed_) + "\nschedule_paused=" + yes(paused_) + "\n";

    for (const MonitorState& monitor : state_.monitors) {
        const LevelRange range = range_of(monitor);
        text += "\n[" + short_monitor_ids(narrow(monitor.id)) + "]\n";
        text += "model=" + narrow(monitor.default_label) + "\n";
        text += std::string("control=") + (monitor.internal ? "windows" : monitor.software ? "darkened picture" : "ddc/ci") + "\n";
        text += "brightness=" + std::to_string(monitor.percent) + "\ndimming=" + std::to_string(shade_of(monitor)) + "\n";
        text += "range=" + std::to_string(range.low) + "-" + std::to_string(range.high) + "\nmatch=" + std::to_string(range.at) + ":" + std::to_string(range.level) + "\nhidden=" + yes(monitor.hidden) + "\n";
        const auto found = std::find_if(details_.begin(), details_.end(), [&](const MonitorDetails& one) { return one.id == monitor.id; });
        if (found == details_.end()) {
            text += monitor.internal ? "" : "capabilities=not read\n";
            continue;
        }
        char code[8];
        std::snprintf(code, sizeof(code), "%02X", found->reset);
        text += "contrast=" + value_or_none(found->contrast) + "\nvolume=" + value_or_none(found->volume) + "\ninput=" +
                value_or_none(found->input) + "\npower=" + found->power + "\nreset_code=" + code + "\n";
        text += "capabilities=" + found->capabilities + "\n";
    }
    text += "\n--- settings ---\n" + shareable_settings(settings_);
    text += "\n--- events ---\n" + (event_log().on() ? event_log().text() : "not recorded: turn on \"Record what happens\" first\n");
    return text;
}

}  // namespace monilux
