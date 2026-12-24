#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "core/settings.h"

namespace monilux {

// One thing a key does. What `amount` means depends on the action.
struct ShortcutStep {
    enum class Action { up, down, set, off, contrast, volume, input, night, theme, profile, vcp };
    Action action = Action::set;
    std::string monitor;  // empty: all of them
    int amount = 50;      // percent; input or VCP value; profile id; night and theme: 0 switch over, 1 on / light, 2 off / dark
    int code = 0;         // vcp only
};

// A key the user added, besides the fixed ones, with one or more steps.
struct Shortcut {
    int id = 0;
    std::string key;     // a KeyBinding as text, empty until one is pressed
    bool cycle = false;  // every press does the next step instead of all of them
    std::vector<ShortcutStep> steps{ShortcutStep{}};
    bool repeats() const;  // may go on while the key is held
};

inline constexpr int kMaxSteps = 8;

int default_amount(ShortcutStep::Action action);
bool for_a_monitor(ShortcutStep::Action action);   // it is about monitors at all
bool needs_monitor(ShortcutStep::Action action);   // one has to be chosen: the values differ between them
bool external_only(ShortcutStep::Action action);   // a built-in panel has no such thing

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
std::string step_key(const char* name, std::size_t index);  // where a step keeps a value

}  // namespace monilux
