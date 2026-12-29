#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace monilux {

// Modifier bits have the values of the Win32 MOD_* constants.
inline constexpr unsigned kAlt = 1, kControl = 2, kShift = 4, kWin = 8;

// Values of KeyBinding::key above the virtual key codes, for what has none.
inline constexpr unsigned kHidKey = 0x10000;        // | HID consumer usage
inline constexpr unsigned kScanKey = 0x20000;       // | scan code, 0x100 for an extended key
inline constexpr unsigned kTiltKey = 0x40000;       // | 1 wheel tilted left, 2 right
inline constexpr unsigned kDeviceKey = 0x80000000;  // | hash of a report from a device's own channel

enum class KeyKind { keyboard, consumer, scan, mouse, device, invalid };
KeyKind key_kind(unsigned key);

struct KeyBinding {
    unsigned modifiers = 0;
    unsigned key = 0;  // virtual key code (mouse buttons included) or one of the marked values
    bool operator==(const KeyBinding&) const = default;
};

std::optional<KeyBinding> parse_binding(std::string_view text);  // "modifiers,key"
std::string to_string(const KeyBinding& binding);
// Without Num Lock the numeric pad is Home, Page Up and the arrows, and stays that. With it, Windows
// hides a held Shift while one of its keys is pressed and sends Page Up in place of 9: told every key
// event, this gives back what was really pressed.
class NumericPad {
public:
    bool hides(unsigned code, unsigned scan);  // a Shift event made up by Windows: to be passed over
    KeyBinding real(const KeyBinding& seen, bool extended) const;

private:
    bool hidden_ = false;
};
bool on_numeric_pad(const KeyBinding& binding);  // its digits with Shift: Windows has no hot key for them

bool is_reserved(const KeyBinding& binding);  // Win+L cannot be changed or blocked

}  // namespace monilux
