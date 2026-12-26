#include "core/monitor_prefs.h"

#include <algorithm>
#include <cwchar>

namespace monilux {

LevelRange make_range(int low, int high) {
    constexpr int kSmallest = 10;
    low = std::clamp(low, 0, 100 - kSmallest);
    return {low, std::clamp(high, low + kSmallest, 100)};
}

int to_hardware(int percent, const LevelRange& range) {
    return range.low + (std::clamp(percent, 0, 100) * (range.high - range.low) + 50) / 100;
}

int from_hardware(int level, const LevelRange& range) {
    const int span = range.high - range.low;
    return ((std::clamp(level, range.low, range.high) - range.low) * 100 + span / 2) / span;
}

std::string monitor_model(std::string_view id) {
    const std::size_t from = id.find('#');
    if (from == std::string_view::npos) return std::string(id);
    return std::string(id.substr(from + 1, id.find('#', from + 1) - from - 1));
}

std::wstring input_name(std::uint8_t code) {
    switch (code) {
    case 0x01: return L"VGA 1";
    case 0x02: return L"VGA 2";
    case 0x03: return L"DVI 1";
    case 0x04: return L"DVI 2";
    case 0x0F: return L"DisplayPort 1";
    case 0x10: return L"DisplayPort 2";
    case 0x11: return L"HDMI 1";
    case 0x12: return L"HDMI 2";
    case 0x13:
    case 0x1B: return L"USB-C";  // not in the standard, but what monitors use
    default: {
        wchar_t text[16];
        swprintf_s(text, L"0x%02X", code);
        return text;
    }
    }
}

bool has_input_name(std::uint8_t code) { return !input_name(code).starts_with(L"0x"); }

std::vector<std::uint8_t> named_inputs(const std::vector<std::uint8_t>& inputs, const std::vector<std::uint8_t>& own) {
    std::vector<std::uint8_t> named;
    for (const std::uint8_t input : inputs) {
        if (has_input_name(input) || std::find(own.begin(), own.end(), input) != own.end()) named.push_back(input);
    }
    if (named.size() < 2) named.clear();
    return named;
}

}  // namespace monilux
