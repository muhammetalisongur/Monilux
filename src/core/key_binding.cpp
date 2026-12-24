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

bool is_reserved(const KeyBinding& binding) { return binding.modifiers == kWin && binding.key == 'L'; }

}  // namespace monilux
