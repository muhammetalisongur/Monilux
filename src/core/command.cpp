#include "core/command.h"

#include <charconv>
#include <optional>

namespace monilux {
namespace {

using Action = ShortcutStep::Action;

std::optional<int> percent(const std::string& text) {
    int value = 0;
    const char* const end = text.data() + text.size();
    const auto [stop, error] = std::from_chars(text.data(), end, value);
    if (text.empty() || error != std::errc{} || stop != end || value < 0 || value > 100) return std::nullopt;
    return value;
}

}  // namespace

Command parse_command(const std::vector<std::string>& arguments) {
    Command command;
    const auto fail = [](std::string why) {
        Command wrong;
        wrong.error = std::move(why);
        return wrong;
    };
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const std::string& option = arguments[i];
        const bool more = i + 1 < arguments.size() && !arguments[i + 1].starts_with("--");
        const auto step = [&](Action action, int amount) { command.steps.push_back({action, "", amount, 0}); };
        if (option == "--help") command.help = true;
        else if (option == "--list") command.list = true;
        else if (option == "--power") step(Action::off, 0);
        else if (option == "--set" || option == "--dim" || option == "--contrast" || option == "--volume" || option == "--up" ||
                 option == "--down") {
            const bool by = option == "--up" || option == "--down";
            const auto value = more ? percent(arguments[++i]) : by ? std::optional(default_amount(Action::up)) : std::nullopt;
            if (!value) return fail(option + " needs a number from 0 to 100");
            if (option == "--dim") step(Action::set, -*value);
            else step(option == "--set" ? Action::set : option == "--contrast" ? Action::contrast : option == "--volume" ? Action::volume
                      : option == "--up" ? Action::up : Action::down, *value);
        } else if (option == "--night" || option == "--theme") {
            const bool night = option == "--night";
            const std::string value = more ? arguments[++i] : "";
            const int amount = value == "toggle" ? 0 : value == (night ? "on" : "light") ? 1 : value == (night ? "off" : "dark") ? 2 : -1;
            if (amount < 0) return fail(option + (night ? " needs on, off or toggle" : " needs light, dark or toggle"));
            step(night ? Action::night : Action::theme, amount);
        } else if (option == "--monitor" || option == "--profile") {
            if (!more || arguments[i + 1].empty()) return fail(option + " needs a name");
            const std::string& name = arguments[++i];
            if (option == "--monitor") {
                command.monitor = name;
            } else {
                step(Action::profile, 0);
                command.profiles.push_back(name);
            }
        } else {
            return fail("unknown: " + option);
        }
    }
    if (!command.help && !command.list && command.steps.empty()) return fail("nothing to do");
    return command;
}

const char* command_help() {
    return "Monilux.exe [--monitor NAME] ACTION...\n"
           "\n"
           "  --set N          brightness, 0 to 100\n"
           "  --up [N]         brighter by N percent, 10 without a number\n"
           "  --down [N]       darker by N percent, on into extra dimming\n"
           "  --dim N          0 % brightness and N percent of extra dimming\n"
           "  --contrast N     contrast, 0 to 100\n"
           "  --volume N       speaker volume, 0 to 100\n"
           "  --power          turns the monitors off, or on again\n"
           "  --night on|off|toggle\n"
           "  --theme light|dark|toggle\n"
           "  --profile NAME   uses a saved profile\n"
           "  --list           monitors with brightness and extra dimming, then profiles\n"
           "\n"
           "Monilux has to be running. Without --monitor every monitor is meant; a part of\n"
           "the name is enough. Exit codes: 0 done, 1 wrong usage, 2 not running, 3 no such\n"
           "monitor or profile, 4 refused (locked, or the feature is turned off).\n";
}

}  // namespace monilux
