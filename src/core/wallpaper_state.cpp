#include "core/wallpaper_state.h"

#include <algorithm>
#include <cwchar>

namespace monilux {
namespace {

std::vector<std::wstring> parts_of(std::wstring_view text) {
    std::vector<std::wstring> parts;
    for (std::size_t at = 0; at <= text.size();) {
        const std::size_t end = std::min(text.find(L'|', at), text.size());
        parts.emplace_back(text.substr(at, end - at));
        at = end + 1;
    }
    return parts;
}

}  // namespace

std::wstring wallpaper_text(const Wallpaper& wallpaper) {
    const std::wstring start = colour_text(wallpaper.colour) + (wallpaper.layout < 0 ? L"" : L":" + std::to_wstring(wallpaper.layout)) + L"|";
    if (!wallpaper.folder.empty()) {
        return start + L"slides|" + std::to_wstring(wallpaper.minutes) + (wallpaper.shuffle ? L"|1|" : L"|0|") + wallpaper.folder;
    }
    if (wallpaper.pictures.empty()) return start + L"colour";
    std::wstring text = start + L"pictures";
    for (const auto& [monitor, file] : wallpaper.pictures) text += L"|" + monitor + L"|" + file;
    return text;
}

std::optional<Wallpaper> parse_wallpaper(std::wstring_view text) {
    auto parts = parts_of(text);
    const auto colour = parse_colour(parts[0].substr(0, 6));
    const std::wstring layout = parts[0].substr(std::min<std::size_t>(parts[0].size(), 6));
    if (!layout.empty() && (layout.size() != 2 || layout[0] != L':' || layout[1] < L'0' || layout[1] > L'5')) return std::nullopt;
    if (!colour || parts.size() < 2) return std::nullopt;
    parts.erase(parts.begin());
    Wallpaper wallpaper;
    wallpaper.colour = *colour;
    if (!layout.empty()) wallpaper.layout = layout[1] - L'0';
    if (parts[0] == L"colour" && parts.size() == 1) return wallpaper;
    if (parts[0] == L"slides" && parts.size() == 4 && !parts[3].empty()) {
        wallpaper.minutes = static_cast<int>(std::wcstol(parts[1].c_str(), nullptr, 10));
        if (wallpaper.minutes <= 0) return std::nullopt;
        wallpaper.minutes = std::min(wallpaper.minutes, 1440);
        wallpaper.shuffle = parts[2] == L"1";
        wallpaper.folder = parts[3];
        return wallpaper;
    }
    if (parts[0] != L"pictures" || parts.size() < 3 || parts.size() % 2 == 0) return std::nullopt;
    for (std::size_t i = 1; i < parts.size(); i += 2) wallpaper.pictures.emplace_back(parts[i], parts[i + 1]);
    return wallpaper;
}

std::wstring colour_text(unsigned colour) {
    constexpr wchar_t kDigits[] = L"0123456789ABCDEF";
    std::wstring text;
    for (int shift = 20; shift >= 0; shift -= 4) text += kDigits[colour >> shift & 0xF];
    return text;
}

std::optional<unsigned> parse_colour(std::wstring_view text) {
    if (text.size() != 6 || text.find_first_not_of(L"0123456789ABCDEFabcdef") != std::wstring_view::npos) return std::nullopt;
    return static_cast<unsigned>(std::wcstoul(std::wstring(text).c_str(), nullptr, 16));
}

std::span<const unsigned> plain_colours(bool light) {
    static constexpr unsigned kLight[] = {0xDCE9F7, 0xF3F3F3, 0xFFFFFF, 0xD9EFE3, 0xFBE7D3, 0xF6DDE3, 0xE6E0F5, 0xEDE6D6, 0xBFD7EA,
                                           0xBFE8F2, 0xFFD9A0, 0xFFC4B0, 0xC6EBB0, 0xF2C2E0, 0xFFF0A0, 0x5B7A99, 0x6B5B8C, 0x4F7F77, 0x8A5A5A, 0x3A4250, 0x1C1C1E};
    static constexpr unsigned kDark[] = {0x202020, 0x000000, 0x0F1B2D, 0x10261F, 0x2B1B12, 0x2A121C, 0x1E1533, 0x2F3640, 0x12343B,
                                          0x3D0F2E, 0x0B3B2E, 0x3A1E05, 0x1A1A4A, 0x4A1010, 0x003344, 0x7A8CA6, 0x8E82AD, 0x7FA39B, 0xA88A8A, 0x9AA3AE, 0xB8A58C};
    return light ? std::span<const unsigned>(kLight) : std::span<const unsigned>(kDark);
}

Placement placed_picture(int layout, int width, int height, int screen_width, int screen_height) {
    if (width <= 0 || height <= 0) return {};
    if (layout == kLayoutTile) return {0, 0, width, height};
    if (layout == kLayoutStretch) return {0, 0, screen_width, screen_height};
    if (layout != kLayoutCenter) {
        const double across = static_cast<double>(screen_width) / width, down = static_cast<double>(screen_height) / height;
        const double scale = layout == kLayoutFit ? std::min(across, down) : std::max(across, down);
        width = std::max(1, static_cast<int>(width * scale + 0.5));
        height = std::max(1, static_cast<int>(height * scale + 0.5));
    }
    return {(screen_width - width) / 2, (screen_height - height) / 2, width, height};
}

std::span<const unsigned> windows_colours() {
    static constexpr unsigned kColours[] = {0xFF8C00, 0xE81123, 0xD13438, 0xC30052, 0xBF0077, 0x9A0089, 0x881798, 0x744DA9, 0x10893E, 0x107C10, 0x018574, 0x2D7D9A,
                                            0x0063B1, 0x6B69D6, 0x8E8CD8, 0x8764B8, 0x038387, 0x486860, 0x525E54, 0x7E735F, 0x4C4A48, 0x515C6B, 0x4A5459, 0x000000};
    return kColours;
}

void migrate_wallpaper(Settings& settings) {
    const std::string mode = settings.get("wallpaper", "mode");
    if (mode == "windows") {
        settings.set("wallpaper", "mode", "own");
        settings.set("wallpaper", "light", "");  // nothing chosen: the picture of Windows
        settings.set("wallpaper", "dark", "");
    }
    if (mode.empty() || mode == "leave" || !settings.get("wallpaper", "applied").empty()) return;
    const std::string applied = settings.get("theme", "applied");
    settings.set("wallpaper", "applied", applied.empty() ? "again" : applied);
}

void migrate_looks(Settings& settings) {
    if (settings.get_int("theme", "looks_apart", 0)) return;
    settings.set("theme", "looks_apart", "1");
    if (settings.get("theme", "mode", "leave") != "leave") return;
    if (settings.get("wallpaper", "mode", "leave") != "leave") settings.set("wallpaper", "mode", "leave");
    for (const char* section : {"accent", "pointers"}) {
        if (settings.get_int(section, "on", 0)) settings.set(section, "on", "0");
    }
}

}  // namespace monilux
