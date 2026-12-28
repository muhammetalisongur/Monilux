#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/settings.h"

namespace monilux {

// What was on the desktop before Monilux put its own pictures there.
struct Wallpaper {
    std::vector<std::pair<std::wstring, std::wstring>> pictures;  // monitor and file; one without a monitor counts for all
    std::wstring folder;  // of a slideshow; then there are no pictures
    unsigned colour = 0;  // 0xRRGGBB, of the plain desktop
    int layout = -1;      // how it lies on the screen, as Windows counts them; -1 not known
    int minutes = 30;
    bool shuffle = false;
};

// As one line for the settings file, the colour and the layout first: "|" cannot be part of a path.
// Neither pictures nor a folder is a plain colour.
std::wstring wallpaper_text(const Wallpaper& wallpaper);
std::optional<Wallpaper> parse_wallpaper(std::wstring_view text);

std::wstring colour_text(unsigned colour);  // RRGGBB
std::optional<unsigned> parse_colour(std::wstring_view text);
// Quiet ones to choose from, the first is what a new user gets.
std::span<const unsigned> plain_colours(bool light);

// Up to 1.0 only the theme knew what was applied, a wallpaper in use is not put there a second time,
// and the pictures of Windows were a source of their own.
void migrate_wallpaper(Settings& settings);

}  // namespace monilux
