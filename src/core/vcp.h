#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace monilux {

namespace vcp {
inline constexpr std::uint8_t kBrightness = 0x10;
inline constexpr std::uint8_t kContrast = 0x12;
inline constexpr std::uint8_t kPreset = 0x14, kRed = 0x16, kGreen = 0x18, kBlue = 0x1A;
inline constexpr std::uint8_t kInput = 0x60;
inline constexpr std::uint8_t kVolume = 0x62;
inline constexpr std::uint8_t kMute = 0x8D;
inline constexpr std::uint8_t kPower = 0xD6, kVersion = 0xDF;
inline constexpr std::uint32_t kPowerOn = 1, kPowerSleep = 4, kPowerFull = 5;  // full: as by its own button
}

// What a monitor reports in its DDC/CI capabilities string.
struct Capabilities {
    std::string text;  // as the monitor wrote it
    std::set<std::uint8_t> codes;
    std::vector<std::uint8_t> inputs;
    std::vector<std::uint8_t> powers;  // empty when the monitor does not say
    bool supports(std::uint8_t code) const { return codes.contains(code); }
};

// nullopt when there is no well formed vcp(...) group.
std::optional<Capabilities> parse_capabilities(std::string_view text);

// How a monitor can be switched off, as a short text that is kept in the settings: "" not asked
// yet, "none" not at all, "any" it can but does not say how, otherwise its values: "1,4,5".
std::string power_support(const Capabilities& capabilities);
// Some monitors leave out of their list what they can do, and some answer a code they do not know
// with the answer before it. So one is asked twice, each time after another known code: `before` and
// `after` are those answers, `first` and `second` what it said about `code`.
struct VcpAnswer {
    std::uint32_t current = 0, maximum = 0;
    bool operator==(const VcpAnswer&) const = default;
};
bool really_supports(std::uint8_t code, VcpAnswer before, VcpAnswer first, VcpAnswer after, VcpAnswer second);
bool can_switch_off(std::string_view support);  // also true while nothing is known
bool can_full_off(std::string_view support);
std::uint32_t power_off_value(std::string_view support, bool full);  // only a value the monitor has

// The code that gives a monitor its own values back: brightness and contrast only where it can,
// otherwise everything at once. nullopt when it offers neither.
inline constexpr std::uint8_t kResetAll = 0x04, kResetLevels = 0x05;
std::optional<std::uint8_t> factory_reset_code(const Capabilities& capabilities);

// The codes that put a monitor back to its factory settings, whatever the value.
bool restores_factory(int code);

// VCP values are relative to a per-monitor maximum.
int to_percent(std::uint32_t value, std::uint32_t maximum);
std::uint32_t from_percent(int percent, std::uint32_t maximum);

}  // namespace monilux
