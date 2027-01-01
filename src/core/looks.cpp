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
// Stronger colours, and then some that are darker than a light theme or lighter than a dark one.
constexpr int kStrong = 11;
constexpr Blend kLightMore[] = {
    {0xA8D4FF, 0xFFC4DC, 0xFFF1D6, 0x7FB2FF}, {0xFFB997, 0xFF9FB4, 0xFFE9B0, 0xFF8E7B}, {0x9BE8C8, 0x8FD0F5, 0xF4FFD9, 0x6FD4BE}, {0xCDB4FF, 0xFFB8E0, 0xFFE9F5, 0xAA9CFF},
    {0xFFE08A, 0xFFB98A, 0xFFFBE0, 0xFFA870}, {0x8FE0EE, 0xB6F0C0, 0xFFFFFF, 0x72C8E8}, {0xF7A8C4, 0xB5C0FF, 0xFFFFFF, 0xEE93BE}, {0xC4E88E, 0xFFEC9C, 0xFFFFEE, 0x93D484},
    {0xA6B8FF, 0xA0EBEB, 0xF6F0FF, 0x9AA6F8}, {0xF5C6AA, 0xC9B6F2, 0xFFF6EC, 0xF2AC88}, {0xFFC2E2, 0xFFD0A8, 0xFFF8F0, 0xFFA6CA},
    {0x35507A, 0x6A4A7E, 0xC98A8E, 0x2F7C9A}, {0x2F5E5A, 0x3E4F7A, 0x7FB59A, 0x24406A}, {0x5A3A5E, 0x8A4A4E, 0xE0A06E, 0x4A3E86},
    {0x0A0A0C, 0x050506, 0x3A3A44, 0x1A1A22}, {0x08080C, 0x040406, 0x2C5BD0, 0x6A1E8E}, {0x0A0706, 0x050303, 0xD05A20, 0x7A1436}};
constexpr Blend kDarkMore[] = {
    {0x120A3A, 0x3A0A4A, 0xD8307A, 0x2A5CE0}, {0x041E2E, 0x06302A, 0x16B89C, 0x1560C0}, {0x2A0A12, 0x14061E, 0xE85C22, 0x9A1A6A}, {0x0A0A2E, 0x1A0636, 0x7048F0, 0x00A0C8},
    {0x08200E, 0x04141A, 0x74B82A, 0x0A8A7A}, {0x200414, 0x0E0620, 0xD01E70, 0x5A2AD8}, {0x1E1404, 0x200A08, 0xD89018, 0xB0361A}, {0x04122E, 0x040A18, 0x2880F0, 0x4A2AD0},
    {0x1C0620, 0x06122A, 0xB44EE0, 0x1A7AD8}, {0x10181C, 0x0C0E18, 0x4AA0B8, 0x8A4A9E}, {0x0E1A2E, 0x2A0A20, 0x00A6D4, 0xB82A56},
    {0x697BA5, 0x9C84AC, 0xD1B5B1, 0x5B88AC}, {0x5F8C86, 0x7B90AC, 0xC6CAAF, 0x4D7390}, {0x8A6C88, 0xAC7F7A, 0xD4B790, 0x776BA5}, {0x757F8D, 0x9099A5, 0xC6CACE, 0x65707B},
    {0x977F67, 0x90727F, 0xD0C09E, 0xA57559}, {0x8478A9, 0x6B7FAF, 0xCABED4, 0x9777A5}};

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

std::span<const Blend> blends(bool light) {
    // After the chosen ones, one for each colour Windows offers but black, going into its neighbour.
    const auto all = [](std::span<const Blend> first, std::span<const Blend> more, bool bright) {
        std::vector<Blend> made(first.begin(), first.end());
        const auto colours = windows_colours().first(windows_colours().size() - 1);
        for (std::size_t i = 0; i < colours.size(); ++i) {
            const unsigned colour = colours[i], next = colours[(i + 3) % colours.size()];
            if (bright) made.push_back({toward(colour, 0xFFFFFF, 0.72f), toward(next, 0xFFFFFF, 0.80f), toward(colour, 0xFFFFFF, 0.92f), toward(next, 0xFFFFFF, 0.62f)});
            else made.push_back({toward(colour, 0x000000, 0.82f), toward(next, 0x000000, 0.88f), toward(colour, 0x000000, 0.36f), toward(next, 0x000000, 0.62f)});
        }
        made.insert(made.end(), more.begin(), more.end());  // last: a chosen one is kept by its number
        return made;
    };
    static const std::vector<Blend> lights = all(kLightBlends, kLightMore, true), darks = all(kDarkBlends, kDarkMore, false);
    return light ? lights : darks;
}

std::vector<int> blend_order(bool light) {
    const int first = static_cast<int>(std::size(kLightBlends)), all = static_cast<int>(blends(light).size()), more = all - static_cast<int>(std::size(kLightMore));
    std::vector<int> order;
    const auto add = [&](int from, int to) {
        for (int i = from; i < to; ++i) order.push_back(i);
    };
    add(0, first);
    add(more, more + kStrong);
    add(first, more);
    add(more + kStrong, all);
    return order;
}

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
        const std::wstring_view number = choice.substr(std::min(choice.size(), start.size()));
        if (!choice.starts_with(start) || number.empty() || number.size() > 2 || number.find_first_not_of(L"0123456789") != std::wstring_view::npos) continue;
        const int index = static_cast<int>(std::wcstol(std::wstring(number).c_str(), nullptr, 10));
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
    static constexpr unsigned kAccents[] = {
        0xFFB900, 0xFF8C00, 0xF7630C, 0xCA5010, 0xDA3B01, 0xEF6950, 0xD13438, 0xFF4343, 0xE74856, 0xE81123, 0xEA005E, 0xC30052,
        0xE3008C, 0xBF0077, 0xC239B3, 0x9A0089, 0x0078D4, 0x0063B1, 0x8E8CD8, 0x6B69D6, 0x8764B8, 0x744DA9, 0xB146C2, 0x881798,
        0x0099BC, 0x2D7D9A, 0x00B7C3, 0x038387, 0x00B294, 0x018574, 0x00CC6A, 0x10893E, 0x7A7574, 0x5D5A58, 0x68768A, 0x515C6B,
        0x567C73, 0x486860, 0x498205, 0x107C10, 0x767676, 0x4C4A48, 0x69797E, 0x4A5459, 0x647C64, 0x525E54, 0x847545, 0x7E735F};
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

unsigned sample_pixel(const AccentSample& sample, float across, float down) {
    const float x = across * 320, y = down * 180;
    // How much of the place a rounded box covers, soft at its edge.
    const auto box = [&](float left, float top, float right, float bottom, float round) {
        if (x < left - 1 || x > right + 1 || y < top - 1 || y > bottom + 1) return 0.0f;
        const float dx = std::max({left + round - x, x - (right - round), 0.0f}), dy = std::max({top + round - y, y - (bottom - round), 0.0f});
        const float inside = std::min({x - left, right - x, y - top, bottom - y});
        const float edge = dx > 0 && dy > 0 ? round - std::sqrt(dx * dx + dy * dy) : inside;
        return std::clamp(edge * 1.5f + 0.5f, 0.0f, 1.0f);
    };
    const unsigned white = 0xFFFFFF, black = 0x000000, base = sample.colour;
    // Windows draws its controls lighter in the dark theme and darker in the light one.
    const unsigned control = sample.light ? toward(base, black, 0.2f) : toward(base, white, 0.45f), on_control = sample.light ? white : black;
    unsigned colour = toward(toward(base, black, 0.55f), toward(base, white, 0.35f), std::clamp((across + 1 - down) / 2, 0.0f, 1.0f));
    const auto lay = [&](unsigned with, float share) { if (share > 0) colour = toward(colour, with, share); };
    const unsigned paper = sample.light ? 0xF3F3F3 : 0x202020, card = sample.light ? 0xFFFFFF : 0x2D2D2D, ink = sample.light ? 0x1B1B1B : 0xF0F0F0;
    const unsigned quiet = toward(paper, ink, 0.35f), title = sample.on_titles ? base : paper;
    lay(black, box(52, 20, 268, 148, 10) * 0.25f);  // the shadow
    const float window = box(54, 18, 266, 144, 8);
    lay(y < 36 ? title : paper, window);
    lay(sample.on_titles ? white : quiet, box(64, 25, 112, 29, 2));
    lay(ink, box(68, 46, 142, 53, 3));                          // a heading
    lay(card, box(68, 62, 252, 92, 5));
    lay(quiet, box(78, 74, 150, 79, 2));
    lay(control, box(218, 70, 244, 84, 7));                     // a switch that is on
    lay(on_control, box(232, 72, 242, 82, 5));
    lay(quiet, box(68, 104, 178, 107, 1.5f));                   // a slider
    lay(control, box(68, 104, 136, 107, 1.5f));
    lay(control, box(130, 99.5f, 142, 111.5f, 6));
    lay(control, box(68, 122, 116, 136, 4));                    // a button
    lay(on_control, box(78, 127, 106, 131, 2));
    lay(control, box(126, 127, 176, 131, 2));                   // a link
    const unsigned bar = sample.on_taskbar && !sample.light_bar ? toward(base, black, 0.2f) : sample.light_bar ? 0xEEEEEE : 0x1C1C1C;
    if (y >= 160) colour = bar;
    for (int i = 0; i < 4; ++i) lay(toward(bar, sample.light_bar ? black : white, 0.55f), box(128.0f + i * 18, 164.5f, 138.0f + i * 18, 174.5f, 2.5f));
    lay(sample.light_bar ? toward(base, black, 0.2f) : toward(base, white, 0.45f), box(147, 176, 155, 178, 1));  // the open program
    return colour;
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

Hue hue_of(unsigned colour) {
    const float r = (colour >> 16 & 0xFF) / 255.0f, g = (colour >> 8 & 0xFF) / 255.0f, b = (colour & 0xFF) / 255.0f;
    const float most = std::max({r, g, b}), span = most - std::min({r, g, b});
    Hue found{0, most > 0 ? span / most : 0, most};
    if (span <= 0) return found;
    const float part = most == r ? (g - b) / span : most == g ? 2 + (b - r) / span : 4 + (r - g) / span;
    found.hue = part < 0 ? part / 6 + 1 : part / 6;
    return found;
}

unsigned colour_of(const Hue& hue) {
    const auto channel = [&](float turn) {
        float at = std::fmod(hue.hue * 6 + turn, 6.0f);
        at = std::clamp(std::min(at, 4 - at), 0.0f, 1.0f);
        const float value = hue.brightness * (1 - hue.fullness * at);
        return static_cast<unsigned>(std::clamp(value, 0.0f, 1.0f) * 255 + 0.5f);
    };
    return channel(5) << 16 | channel(3) << 8 | channel(1);
}

}  // namespace monilux
