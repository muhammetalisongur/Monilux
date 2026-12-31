// Commands from another start of the program: `Monilux.exe --set 40`.
#include "app/controller.h"

#include <algorithm>

#include "app/command_client.h"
#include "app/language.h"
#include "core/event_log.h"
#include "core/command.h"

namespace monilux {
namespace {

// The one with that name, else the only one whose name has it in it. -1 none, -2 several.
int find_name(const std::vector<std::wstring>& names, const std::wstring& wanted) {
    int found = -1;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (CompareStringOrdinal(names[i].c_str(), -1, wanted.c_str(), -1, TRUE) == CSTR_EQUAL) return static_cast<int>(i);
        if (FindStringOrdinal(FIND_FROMSTART, names[i].c_str(), -1, wanted.c_str(), -1, TRUE) < 0) continue;
        found = found == -1 ? static_cast<int>(i) : -2;
    }
    return found;
}

}  // namespace

bool Controller::on_command(HWND from, const COPYDATASTRUCT& data) {
    if (data.dwData != kCommandData || data.cbData > kMostCommandBytes || (data.cbData && !data.lpData)) return false;
    std::vector<std::string> arguments;
    std::string text(static_cast<const char*>(data.lpData), data.cbData);
    for (std::size_t start = 0; start < text.size();) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        arguments.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    std::string answer;
    const int code = static_cast<int>(run_command(arguments, answer));
    log_event("command line: result " + std::to_string(code));
    COPYDATASTRUCT back{static_cast<ULONG_PTR>(code), static_cast<DWORD>(answer.size()), answer.data()};
    DWORD_PTR ignored = 0;
    SendMessageTimeoutW(from, WM_COPYDATA, reinterpret_cast<WPARAM>(window_), reinterpret_cast<LPARAM>(&back), SMTO_ABORTIFHUNG, 1000, &ignored);
    return true;
}

// Everything is looked up before anything is done.
CommandResult Controller::run_command(const std::vector<std::string>& arguments, std::string& answer) {
    using Action = ShortcutStep::Action;
    const auto say = [&](CommandResult result, const std::string& text) {
        answer = "Monilux: " + text + "\n";
        return result;
    };
    if (!has(Feature::commands)) return say(CommandResult::refused, "the command line is turned off in the settings");
    Command command = parse_command(arguments);
    if (!command.error.empty()) return say(CommandResult::usage, command.error);

    if (!command.monitor.empty()) {
        std::vector<std::wstring> names;
        for (const MonitorState& monitor : state_.monitors) names.push_back(monitor.label);
        const int found = find_name(names, widen(command.monitor));
        if (found < 0) {
            return say(CommandResult::not_found, (found == -1 ? "no monitor is called " : "more than one monitor is called ") + command.monitor);
        }
        for (ShortcutStep& step : command.steps) step.monitor = narrow(state_.monitors[static_cast<std::size_t>(found)].id);
    }
    std::size_t next = 0;
    for (ShortcutStep& step : command.steps) {
        if (!step_available(step.action) || (step.amount < 0 && !has(Feature::dimming))) {
            return say(CommandResult::refused, "this feature is turned off in the settings");
        }
        if (step.action != Action::profile) continue;
        const std::string& wanted = command.profiles[next++];
        const auto ids = saved_profiles();
        std::vector<std::wstring> names;
        for (const int id : ids) names.push_back(profile_name(id));
        const int found = find_name(names, widen(wanted));
        if (found < 0) {
            return say(CommandResult::not_found, (found == -1 ? "no saved profile is called " : "more than one profile is called ") + wanted);
        }
        step.amount = ids[static_cast<std::size_t>(found)];
    }
    if (!command.steps.empty() && locked_) return say(CommandResult::refused, "the computer is locked");
    if (!command.steps.empty() && state_.monitors.empty()) return say(CommandResult::not_found, "no monitor has answered yet");
    for (const ShortcutStep& step : command.steps) {
        // Asked for by name it is wanted now, not switched back.
        if (step.action == Action::profile) apply_profile(step.amount);
        else run_step(step);
    }
    if (!command.steps.empty()) {
        flyout_.update(rows(), linked());
        settings_window_.refresh();
    }
    if (command.list) {
        for (const MonitorState& monitor : state_.monitors) {
            answer += "monitor\t" + narrow(monitor.label) + "\t" + std::to_string(monitor.percent) + "\t" + std::to_string(shade_of(monitor)) + "\n";
        }
        for (const int id : saved_profiles()) {
            answer += "profile\t" + narrow(profile_name(id)) + (id == active_profile_ ? "\tactive" : "") + "\n";
        }
    }
    return CommandResult::done;
}

}  // namespace monilux
