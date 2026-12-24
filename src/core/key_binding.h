#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace monilux {

// Modifier bits have the values of the Win32 MOD_* constants.
inline constexpr unsigned kAlt = 1, kControl = 2, kShift = 4, kWin = 8;

// Marks a key that has no virtual key code and is only known by its HID consumer usage.
inline constexpr unsigned kHidKey = 0x10000;

struct KeyBinding {
    unsigned modifiers = 0;
    unsigned key = 0;  // virtual key code, or kHidKey | consumer usage
    bool operator==(const KeyBinding&) const = default;
};

std::optional<KeyBinding> parse_binding(std::string_view text);  // "modifiers,key"
std::string to_string(const KeyBinding& binding);
bool is_reserved(const KeyBinding& binding);  // Win+L cannot be changed or blocked

}  // namespace monilux
