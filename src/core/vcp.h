#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <string_view>
#include <vector>

namespace monilux {

namespace vcp {
inline constexpr std::uint8_t kBrightness = 0x10;
inline constexpr std::uint8_t kContrast = 0x12;
inline constexpr std::uint8_t kInput = 0x60;
inline constexpr std::uint8_t kVolume = 0x62;
inline constexpr std::uint8_t kMute = 0x8D;
inline constexpr std::uint8_t kPower = 0xD6;
}

// What a monitor reports in its DDC/CI capabilities string.
struct Capabilities {
    std::set<std::uint8_t> codes;
    std::vector<std::uint8_t> inputs;
    bool supports(std::uint8_t code) const { return codes.contains(code); }
};

// nullopt when there is no well formed vcp(...) group.
std::optional<Capabilities> parse_capabilities(std::string_view text);

// VCP values are relative to a per-monitor maximum.
int to_percent(std::uint32_t value, std::uint32_t maximum);
std::uint32_t from_percent(int percent, std::uint32_t maximum);

}  // namespace monilux
