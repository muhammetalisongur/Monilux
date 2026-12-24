#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "core/settings.h"

namespace monilux {

// A key the user added, besides the fixed ones: what it does and to which monitor.
struct Shortcut {
    enum class Action { up, down, set, off };
    int id = 0;
    std::string key;      // a KeyBinding as text, empty until one is pressed
    Action action = Action::set;
    std::string monitor;  // empty: all of them
    int amount = 50;      // the level to set, or the size of a step
};

std::vector<Shortcut> shortcuts(const Settings& settings);
int add_shortcut(Settings& settings);  // the new id; ids are never used twice
void save_shortcut(Settings& settings, const Shortcut& shortcut);
void remove_shortcut(Settings& settings, int id);

// The section and key in the settings that hold this binding now; empty when it is free.
struct KeyOwner {
    std::string section, key;
    bool operator==(const KeyOwner&) const = default;
};
KeyOwner key_owner(const Settings& settings, std::string_view binding);
std::string shortcut_section(int id);

}  // namespace monilux
