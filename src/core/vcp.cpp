#include "core/vcp.h"

#include <algorithm>
#include <cctype>

namespace monilux {
namespace {

int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Start of the body of "vcp(", or npos.
std::size_t find_vcp(std::string_view text) {
    for (std::size_t i = 0; i + 4 <= text.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(text[i])) == 'v' &&
            std::tolower(static_cast<unsigned char>(text[i + 1])) == 'c' &&
            std::tolower(static_cast<unsigned char>(text[i + 2])) == 'p' && text[i + 3] == '(') {
            return i + 4;
        }
    }
    return std::string_view::npos;
}

}  // namespace

std::optional<Capabilities> parse_capabilities(std::string_view text) {
    std::size_t i = find_vcp(text);
    if (i == std::string_view::npos) return std::nullopt;

    Capabilities result;
    int depth = 0;
    std::uint8_t code = 0;
    while (i < text.size()) {
        const char c = text[i];
        if (c == '(') {
            ++depth;
            ++i;
        } else if (c == ')') {
            if (depth == 0) return result;
            --depth;
            ++i;
        } else if (hex(c) >= 0 && i + 1 < text.size() && hex(text[i + 1]) >= 0) {
            const auto value = static_cast<std::uint8_t>(hex(c) * 16 + hex(text[i + 1]));
            if (depth == 0) {
                code = value;
                result.codes.insert(value);
            } else if (depth == 1 && code == vcp::kInput) {
                result.inputs.push_back(value);
            } else if (depth == 1 && code == vcp::kPower) {
                result.powers.push_back(value);
            }
            i += 2;
        } else {
            ++i;
        }
    }
    return std::nullopt;  // the group never closed
}

bool really_supports(std::uint8_t code, VcpAnswer before, VcpAnswer first, VcpAnswer after, VcpAnswer second) {
    if (before == after || first != second) return false;  // nothing to tell an echo by, or one
    const std::uint32_t value = first.current & 0xFF;
    switch (code) {
    case vcp::kMute: return value == 1 || value == 2;
    case vcp::kPower: return value >= 1 && value <= 5 && first.maximum <= 5;
    default: return first.maximum > 0 && first.maximum <= 255 && first.current <= first.maximum;
    }
}

std::string power_support(const Capabilities& capabilities) {
    if (!capabilities.supports(vcp::kPower)) return "none";
    std::string text;
    for (const std::uint8_t value : capabilities.powers) text += (text.empty() ? "" : ",") + std::to_string(value);
    return text.empty() ? "any" : text;
}

namespace {

bool lists(std::string_view support, std::uint32_t wanted) {
    const std::string value = std::to_string(wanted);
    for (std::size_t start = 0; start <= support.size();) {
        const std::size_t end = std::min(support.find(',', start), support.size());
        if (support.substr(start, end - start) == value) return true;
        start = end + 1;
    }
    return false;
}

}  // namespace

bool can_switch_off(std::string_view support) {
    if (support.empty() || support == "any") return true;
    return lists(support, 2) || lists(support, 3) || lists(support, vcp::kPowerSleep) || lists(support, vcp::kPowerFull);
}

bool can_full_off(std::string_view support) { return support == "any" || lists(support, vcp::kPowerFull); }

std::uint32_t power_off_value(std::string_view support, bool full) {
    if (full && can_full_off(support)) return vcp::kPowerFull;
    for (const std::uint32_t value : {vcp::kPowerSleep, 3u, 2u, vcp::kPowerFull}) {
        if (lists(support, value)) return value;
    }
    return vcp::kPowerSleep;
}

std::optional<std::uint8_t> factory_reset_code(const Capabilities& capabilities) {
    for (const std::uint8_t code : {kResetLevels, kResetAll}) {
        if (capabilities.supports(code)) return code;
    }
    return std::nullopt;
}

bool restores_factory(int code) { return code == 0x04 || code == 0x05 || code == 0x06 || code == 0x08 || code == 0x0A; }

int to_percent(std::uint32_t value, std::uint32_t maximum) {
    if (maximum == 0) return 0;
    const std::uint64_t clamped = std::min(value, maximum);
    return static_cast<int>((clamped * 100 + maximum / 2) / maximum);
}

std::uint32_t from_percent(int percent, std::uint32_t maximum) {
    const std::uint64_t clamped = static_cast<std::uint64_t>(std::clamp(percent, 0, 100));
    return static_cast<std::uint32_t>((clamped * maximum + 50) / 100);
}

}  // namespace monilux
