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
    if (binding.modifiers > 15 || binding.key == 0) return std::nullopt;
    const bool usage = binding.key > kHidKey && binding.key <= (kHidKey | 0xFFFF);
    if (binding.key > 254 && !usage) return std::nullopt;
    return binding;
}

std::string to_string(const KeyBinding& binding) {
    return std::to_string(binding.modifiers) + "," + std::to_string(binding.key);
}

bool is_reserved(const KeyBinding& binding) { return binding.modifiers == kWin && binding.key == 'L'; }

}  // namespace monilux
