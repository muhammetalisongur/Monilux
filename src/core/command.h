#pragma once

#include <string>
#include <vector>

#include "core/shortcuts.h"

namespace monilux {

// What `Monilux.exe --set 40 --monitor BenQ` asks the running Monilux to do. The names of
// monitors and profiles are as typed; whoever runs it looks them up.
struct Command {
    bool help = false, list = false;
    std::string monitor;              // empty: all of them
    std::vector<ShortcutStep> steps;  // set: below 0 is extra dimming
    std::vector<std::string> profiles;  // of the profile steps, in their order
    std::string error;                // not empty: nothing else counts
};

Command parse_command(const std::vector<std::string>& arguments);
const char* command_help();

// Exit codes of the program.
enum class CommandResult { done = 0, usage = 1, not_running = 2, not_found = 3, refused = 4 };

}  // namespace monilux
