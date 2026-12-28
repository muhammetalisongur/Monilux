#include "core/looks.h"

#include <algorithm>
#include <cmath>

#include "core/wallpaper_state.h"

namespace monilux {
namespace {

constexpr Blend kLightBlends[] = {
    {0xDCEBFA, 0xF7E9F3, 0xFFFFFF, 0xBBD7F5}, {0xFFE9D6, 0xFBD3D9, 0xFFF7E8, 0xF6B8A8}, {0xE2F4EA, 0xD3E9F6, 0xFFFFFF, 0xA9DDC6},
    {0xEFE7FB, 0xD9E2FB, 0xFFF5FC, 0xC2B2EE}, {0xFFF6D9, 0xFFE2C2, 0xFFFFFF, 0xFFCB8A}, {0xF1F3F6, 0xDDE3EA, 0xFFFFFF, 0xC3CDD9},
    {0xFCE4EC, 0xE8EAFB, 0xFFFFFF, 0xF5B5CE}, {0xD9F3F5, 0xE9F7E2, 0xFFFFFF, 0x9FDDE0}};
constexpr Blend kDarkBlends[] = {
    {0x0B1026, 0x1B1240, 0x3B3FA0, 0x0E3A5C}, {0x1A0B1E, 0x2B0F1B, 0x8A2F4F, 0x4A1C5E}, {0x06181A, 0x0B2A2B, 0x14706B, 0x0A3E5A},
    {0x14102B, 0x07101F, 0x6B3FC0, 0x173A78}, {0x1C120B, 0x120B14, 0xA5561F, 0x5A1F3A}, {0x101216, 0x1B1F26, 0x3A4453, 0x272C36},
    {0x081420, 0x04080F, 0x1F6FA8, 0x0F2F5F}, {0x0C170F, 0x07100D, 0x2F7D45, 0x155050}};

float part(unsigned colour, int shift) { return static_cast<float>(colour >> shift & 0xFF); }

// How strongly a light shines at a distance from its middle: soft at both ends.
float shine(float dx, float dy, float reach) {
    const float t = std::clamp(1 - std::sqrt(dx * dx + dy * dy) / reach, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

unsigned toward(unsigned colour, unsigned other, float share) {
    unsigned mixed = 0;
    for (const int shift : {16, 8, 0}) {
        mixed |= static_cast<unsigned>(std::lround(part(colour, shift) + (part(other, shift) - part(colour, shift)) * share)) << shift;
    }
    return mixed;
}

constexpr std::wstring_view kBlendLight = L"blend:light:", kBlendDark = L"blend:dark:";
constexpr std::size_t kMostRecent = 12;

}  // namespace

const wchar_t* const kPointerNames[kPointers] = {L"Arrow", L"Help", L"AppStarting", L"Wait", L"Crosshair", L"IBeam", L"NWPen", L"No", L"SizeNS",
                                                 L"SizeWE", L"SizeNWSE", L"SizeNESW", L"SizeAll", L"UpArrow", L"Hand", L"Pin", L"Person"};

std::span<const Blend> blends(bool light) { return light ? std::span<const Blend>(kLightBlends) : std::span<const Blend>(kDarkBlends); }

unsigned blend_pixel(const Blend& blend, float across, float down) {
    const float along = (across + down) / 2;
    const float upper = shine((across - 0.82f) * 1.3f, down - 0.12f, 0.95f) * 0.85f, lower = shine((across - 0.12f) * 1.3f, down - 0.95f, 0.85f) * 0.85f;
    unsigned result = 0;
    for (const int shift : {16, 8, 0}) {
        float value = part(blend.from, shift) + (part(blend.to, shift) - part(blend.from, shift)) * along;
        value += (part(blend.upper, shift) - value) * upper;
        value += (part(blend.lower, shift) - value) * lower;
        result |= static_cast<unsigned>(std::clamp(std::lround(value), 0l, 255l)) << shift;
    }
    return result;
}

std::wstring colour_choice_text(unsigned colour) { return L"#" + colour_text(colour); }

std::wstring blend_choice_text(bool light, int index) { return std::wstring(light ? kBlendLight : kBlendDark) + std::to_wstring(index); }

std::optional<unsigned> chosen_colour(std::wstring_view choice) { return choice.starts_with(L'#') ? parse_colour(choice.substr(1)) : std::nullopt; }

const Blend* chosen_blend(std::wstring_view choice) {
    for (const bool light : {true, false}) {
        const std::wstring_view start = light ? kBlendLight : kBlendDark;
        if (!choice.starts_with(start) || choice.size() != start.size() + 1) continue;
        const int index = choice.back() - L'0';
        if (index >= 0 && index < static_cast<int>(blends(light).size())) return &blends(light)[index];
    }
    return nullptr;
}

std::vector<std::wstring> parted(std::wstring_view text) {
    std::vector<std::wstring> parts;
    for (std::size_t at = 0; at <= text.size();) {
        const std::size_t end = std::min(text.find(L'|', at), text.size());
        parts.emplace_back(text.substr(at, end - at));
        at = end + 1;
    }
    return parts;
}

std::wstring joined(const std::vector<std::wstring>& parts) {
    std::wstring text;
    for (std::size_t i = 0; i < parts.size(); ++i) text += (i ? L"|" : L"") + parts[i];
    return text;
}

std::vector<std::wstring> recent_pictures(std::wstring_view recent) {
    auto parts = parted(recent);
    std::erase(parts, L"");
    return parts;
}

std::wstring with_recent(std::wstring_view recent, const std::wstring& path) {
    auto parts = recent_pictures(recent);
    std::erase(parts, path);
    parts.insert(parts.begin(), path);
    if (parts.size() > kMostRecent) parts.resize(kMostRecent);
    return joined(parts);
}

std::span<const unsigned> accents() {
    static constexpr unsigned kAccents[] = {0x0078D4, 0x0063B1, 0x4F6BED, 0x6B69D6, 0x744DA9, 0x8764B8, 0xB146C2, 0xC239B3, 0xE3008C, 0xEA005E, 0xE81123, 0xD13438,
                                            0xDA3B01, 0xF7630C, 0xFF8C00, 0xFFB900, 0x498205, 0x107C10, 0x10893E, 0x00B294, 0x038387, 0x00B7C3, 0x69797E, 0x5D5A58};
    return kAccents;
}

std::array<std::uint8_t, 32> accent_palette(unsigned colour) {
    const unsigned shades[] = {toward(colour, 0xFFFFFF, 0.65f), toward(colour, 0xFFFFFF, 0.45f), toward(colour, 0xFFFFFF, 0.22f), colour,
                               toward(colour, 0x000000, 0.2f), toward(colour, 0x000000, 0.42f), toward(colour, 0x000000, 0.65f), 0xF7630C};
    std::array<std::uint8_t, 32> bytes{};
    for (std::size_t i = 0; i < std::size(shades); ++i) {
        bytes[i * 4] = static_cast<std::uint8_t>(shades[i] >> 16);
        bytes[i * 4 + 1] = static_cast<std::uint8_t>(shades[i] >> 8);
        bytes[i * 4 + 2] = static_cast<std::uint8_t>(shades[i]);
    }
    return bytes;
}

std::vector<std::wstring> pointer_files(std::wstring_view scheme) {
    std::vector<std::wstring> files;
    for (std::size_t at = 0; files.size() < kPointers;) {
        const std::size_t end = std::min(scheme.find(L',', at), scheme.size());
        const std::wstring_view file = scheme.substr(at, end - at);
        if (file.starts_with(L'@')) break;  // an older scheme has fewer
        files.emplace_back(file);
        if (end == scheme.size()) break;
        at = end + 1;
    }
    files.resize(kPointers);
    return files;
}

std::int64_t theme_wait(const ThemeChange& change) {
    if (change.by_hand) return 0;
    if (change.postponed > change.now) return change.postponed - change.now;
    if (change.playing) return 60;
    return std::max<std::int64_t>(change.wanted_unused - change.unused, 0);
}

}  // namespace monilux
