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

// How Windows counts the ways a picture lies on the screen.
enum Layout { kLayoutCenter, kLayoutTile, kLayoutStretch, kLayoutFit, kLayoutFill, kLayoutSpan };
// Where a picture lies on a screen of its own, in pixels of that screen. Of tiles it is the first.
struct Placement {
    int x = 0, y = 0, width = 0, height = 0;
};
Placement placed_picture(int layout, int width, int height, int screen_width, int screen_height);

std::wstring colour_text(unsigned colour);  // RRGGBB
std::optional<unsigned> parse_colour(std::wstring_view text);
// Quiet ones for the theme, and a few that are darker or lighter than it.
std::span<const unsigned> plain_colours(bool light);
std::span<const unsigned> windows_colours();  // those of the background settings of Windows

// Up to 1.0 only the theme knew what was applied, a wallpaper in use is not put there a second time,
// and the pictures of Windows were a source of their own.
void migrate_wallpaper(Settings& settings);
// Up to 1.0.1 the wallpaper, the accent colour and the pointers rested while the theme was left to
// Windows. Whoever had it so sees no change: they are off then, once.
void migrate_looks(Settings& settings);

}  // namespace monilux
