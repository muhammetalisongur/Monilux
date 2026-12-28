#include "core/key_binding.h"

#include <charconv>

namespace monilux {

std::optional<KeyBinding> parse_binding(std::string_view text) {
    KeyBinding binding;
    const char* const end = text.data() + text.size();
    const auto first = std::from_chars(text.data(), end, binding.modifiers);
    if (first.ec != std::errc{} || first.ptr == end || *first.ptr != ',') return std::nullopt;
    const auto second = std::from_chars(first.ptr + 1, end, binding.key);
    if (second.ec != std::errc{} || second.ptr != end) return std::nullopt;
    if (binding.modifiers > 15 || key_kind(binding.key) == KeyKind::invalid) return std::nullopt;
    return binding;
}

KeyKind key_kind(unsigned key) {
    if (key & kDeviceKey) return KeyKind::device;
    if (key == 4 || key == 5 || key == 6) return KeyKind::mouse;  // middle, back, forward
    if (key == kTiltKey + 1 || key == kTiltKey + 2) return KeyKind::mouse;
    if (key > 6 && key <= 254) return KeyKind::keyboard;  // the two main buttons stay buttons
    if (key == 3) return KeyKind::keyboard;               // Ctrl + Break
    if (key > kHidKey && key <= (kHidKey | 0xFFFF)) return KeyKind::consumer;
    if (key > kScanKey && key <= (kScanKey | 0x1FF)) return KeyKind::scan;
    return KeyKind::invalid;
}

std::string to_string(const KeyBinding& binding) {
    return std::to_string(binding.modifiers) + "," + std::to_string(binding.key);
}

bool NumericPad::hides(unsigned code, unsigned scan) {
    if (code != 0x10 && code != 0xA0 && code != 0xA1) return false;
    const bool made_up = (scan & 0x200) != 0;
    // The made up ones come in pairs: up before the key, down after it.
    hidden_ = made_up && !hidden_;
    return made_up;
}

KeyBinding NumericPad::real(const KeyBinding& seen, bool extended) const {
    const unsigned modifiers = seen.modifiers | (hidden_ ? kShift : 0);
    // The keys beside the pad are the extended ones; alone, a key is what Num Lock makes of it.
    if (!modifiers || extended) return seen;
    constexpr struct { unsigned sent, pad; } keys[] = {{0x2D, 0x60}, {0x23, 0x61}, {0x28, 0x62}, {0x22, 0x63}, {0x25, 0x64}, {0x0C, 0x65},
                                                       {0x27, 0x66}, {0x24, 0x67}, {0x26, 0x68}, {0x21, 0x69}, {0x2E, 0x6E}};
    for (const auto& key : keys) {
        if (key.sent == seen.key) return {modifiers, key.pad};
    }
    return seen;
}

bool on_numeric_pad(const KeyBinding& binding) {
    return binding.modifiers && ((binding.key >= 0x60 && binding.key <= 0x69) || binding.key == 0x6E);
}

bool is_reserved(const KeyBinding& binding) { return binding.modifiers == kWin && binding.key == 'L'; }

}  // namespace monilux
