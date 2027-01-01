#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace monilux {

// What changes along with the theme: pictures Monilux draws itself, the accent colour, the pointers,
// and when an automatic change may happen.

// A picture of soft colours. All are 0xRRGGBB.
struct Blend {
    unsigned from, to;       // from one corner to the other
    unsigned upper, lower;   // two lights over it
};
std::span<const Blend> blends(bool light);
std::vector<int> blend_order(bool light);  // as they are offered, by their numbers
// The colour at a place of the picture, both from 0 to 1.
unsigned blend_pixel(const Blend& blend, float across, float down);

// A chosen wallpaper is one line: the path of a picture, "#RRGGBB" or "blend:light:0".
std::wstring colour_choice_text(unsigned colour);
std::wstring blend_choice_text(bool light, int index);
std::optional<unsigned> chosen_colour(std::wstring_view choice);
const Blend* chosen_blend(std::wstring_view choice);  // null when it is something else

// The pictures chosen last, the newest first and each once.
std::wstring with_recent(std::wstring_view recent, const std::wstring& path);
std::vector<std::wstring> recent_pictures(std::wstring_view recent);

std::span<const unsigned> accents();  // to choose from, those of the Windows settings in their order
// The eight colours Windows keeps for an accent, light to dark and one apart, as R G B 0.
std::array<std::uint8_t, 32> accent_palette(unsigned colour);

// A small desktop in an accent colour: a window with its controls and the taskbar. A place of it as
// in blend_pixel(); it is 16 to 9.
struct AccentSample {
    unsigned colour = 0;
    bool light = false;                    // the windows
    bool light_bar = false;                // the taskbar
    bool on_taskbar = false, on_titles = false;  // shown there too
};
unsigned sample_pixel(const AccentSample& sample, float across, float down);

// A pointer scheme as Windows lists it: files in a fixed order, separated by commas. What follows
// them is where its name is written.
inline constexpr int kPointers = 17;
extern const wchar_t* const kPointerNames[kPointers];  // of the registry values
std::vector<std::wstring> pointer_files(std::wstring_view scheme);  // always kPointers of them
// What was set before, as one line for the settings file; "|" cannot be part of a path.
// A colour by its hue, how full and how bright it is, each from 0 to 1.
struct Hue {
    float hue = 0, fullness = 0, brightness = 0;
};
Hue hue_of(unsigned colour);
unsigned colour_of(const Hue& hue);

std::wstring joined(const std::vector<std::wstring>& parts);
std::vector<std::wstring> parted(std::wstring_view text);

// An automatic change of the theme that is due: seconds to wait first, 0 to do it now.
struct ThemeChange {
    std::int64_t now = 0, postponed = 0;  // Unix seconds
    bool by_hand = false;                 // something was just chosen: nothing makes it wait
    bool playing = false;
    std::int64_t unused = 0, wanted_unused = 0;  // seconds without a key or the mouse
};
std::int64_t theme_wait(const ThemeChange& change);

}  // namespace monilux
