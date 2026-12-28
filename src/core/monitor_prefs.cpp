#include "core/monitor_prefs.h"

#include <algorithm>
#include <cwchar>

namespace monilux {

LevelRange make_range(int low, int high) {
    constexpr int kSmallest = 10;
    low = std::clamp(low, 0, 100 - kSmallest);
    return {low, std::clamp(high, low + kSmallest, 100), 0, 0};
}

LevelRange with_match(LevelRange range, int at, int level) {
    const bool between = at > 0 && at < 100 && level > range.low && level < range.high;
    range.at = between ? at : 0;
    range.level = between ? level : 0;
    return range;
}

namespace {

// The point on the line from (a, c) to (b, d), rounded; a < b and c <= d.
int along(int x, int a, int b, int c, int d) { return c + ((x - a) * (d - c) + (b - a) / 2) / (b - a); }

}  // namespace

int to_hardware(int percent, const LevelRange& range) {
    percent = std::clamp(percent, 0, 100);
    if (!range.at) return along(percent, 0, 100, range.low, range.high);
    if (percent <= range.at) return along(percent, 0, range.at, range.low, range.level);
    return along(percent, range.at, 100, range.level, range.high);
}

int from_hardware(int level, const LevelRange& range) {
    level = std::clamp(level, range.low, range.high);
    if (!range.at) return along(level, range.low, range.high, 0, 100);
    if (level <= range.level) return along(level, range.low, range.level, 0, range.at);
    return along(level, range.level, range.high, range.at, 100);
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

std::wstring input_name(std::uint8_t code, const std::vector<std::uint8_t>& inputs) {
    std::wstring name = input_name(code);
    if (!name.ends_with(L" 1")) return name;
    const std::wstring kind = name.substr(0, name.size() - 2);
    const bool more = std::any_of(inputs.begin(), inputs.end(), [&](std::uint8_t other) { return input_name(other) == kind + L" 2"; });
    return more ? name : kind;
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
