#include "core/scenes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace monilux {
namespace {

struct Colour {
    float r = 0, g = 0, b = 0;
    Colour(unsigned value) : r(static_cast<float>(value >> 16 & 0xFF)), g(static_cast<float>(value >> 8 & 0xFF)), b(static_cast<float>(value & 0xFF)) {}
    void lay(const Colour& over, float share) {
        r += (over.r - r) * share;
        g += (over.g - g) * share;
        b += (over.b - b) * share;
    }
    unsigned value() const {
        const auto byte = [](float part) { return static_cast<unsigned>(std::clamp(std::lround(part), 0l, 255l)); };
        return byte(r) << 16 | byte(g) << 8 | byte(b);
    }
};

Colour between(unsigned from, unsigned to, float share) {
    Colour colour(from);
    colour.lay(Colour(to), share);
    return colour;
}

float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float random_at(int x, int y, unsigned seed) {
    std::uint32_t mixed = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u + seed * 2246822519u;
    mixed = (mixed ^ mixed >> 13) * 1274126177u;
    return static_cast<float>((mixed ^ mixed >> 16) & 0xFFFF) / 65535.0f;
}

float noise(float x, float y, unsigned seed) {
    const float left = std::floor(x), top = std::floor(y);
    const int ix = static_cast<int>(left), iy = static_cast<int>(top);
    const float u = smooth(x - left), v = smooth(y - top);
    const float upper = random_at(ix, iy, seed) + (random_at(ix + 1, iy, seed) - random_at(ix, iy, seed)) * u;
    const float lower = random_at(ix, iy + 1, seed) + (random_at(ix + 1, iy + 1, seed) - random_at(ix, iy + 1, seed)) * u;
    return upper + (lower - upper) * v;
}

float layered_noise(float x, float y, unsigned seed, int steps) {
    float sum = 0, weight = 0.5f;
    for (int i = 0; i < steps; ++i, weight /= 2, x *= 2.03f, y *= 2.03f) sum += noise(x, y, seed + i) * weight;
    return sum;
}

constexpr SceneKind H = SceneKind::hills, S = SceneKind::sky, W = SceneKind::waves;
constexpr Scene kHillsLight[] = {
    {H, true, 0xBFDDF5, 0xFDF1E3, 0xFFFFFF, 0xC3D6E6, 0x6F93AE, 0.70f, 0.30f, 0.045f, 5, 11}, {H, true, 0xF9D9C4, 0xFFF3E0, 0xFFFFFF, 0xEBC3B4, 0xA8747B, 0.32f, 0.36f, 0.055f, 5, 23},
    {H, true, 0xCDE9E1, 0xF8FBEF, 0xFFFDEB, 0xB9DCCB, 0x5F957F, 0.62f, 0.26f, 0.040f, 6, 37},  {H, true, 0xDAD5F3, 0xFCEBF2, 0xFFFFFF, 0xCBC1E4, 0x7F75A8, 0.25f, 0.30f, 0.050f, 5, 41},
    {H, true, 0xFCE7B8, 0xFFF8E7, 0xFFFFFF, 0xF0CF9A, 0xBD8650, 0.52f, 0.34f, 0.060f, 4, 59},  {H, true, 0xE3EBF2, 0xFFFFFF, 0xFFFFFF, 0xD3DEE8, 0x8798A8, 0.78f, 0.24f, 0.035f, 6, 67},
    {H, true, 0xF7CBD3, 0xFDEFE6, 0xFFF9F0, 0xE8B3C0, 0x99617F, 0.45f, 0.38f, 0.065f, 5, 73},  {H, true, 0xB4E1EE, 0xF0FAF7, 0xFFFFFF, 0xA9D5DB, 0x4A8794, 0.82f, 0.32f, 0.045f, 5, 89},
    {H, true, 0x7FC4F2, 0xFFE3C2, 0xFFFFFF, 0x9CC3E0, 0x2F6E9E, 0.24f, 0.34f, 0.050f, 6, 97},  {H, true, 0xFFB48A, 0xFFE9C9, 0xFFFFFF, 0xF59A86, 0x8E3B5A, 0.66f, 0.42f, 0.070f, 5, 101},
    {H, true, 0x9ED9A8, 0xF6F7C9, 0xFFFFF0, 0x8CCB8F, 0x2E7D5B, 0.36f, 0.28f, 0.045f, 6, 107}, {H, true, 0xC9A6F0, 0xFFD3E2, 0xFFFFFF, 0xB58BDD, 0x5A3E96, 0.74f, 0.34f, 0.055f, 5, 113},
    // Dusk, and nearly black: dark pictures under light windows.
    {H, true, 0x3E6C94, 0xE2B08C, 0xFFE7C4, 0x5D7C98, 0x1E3448, 0.62f, 0.46f, 0.050f, 6, 127}, {H, true, 0x5A4A86, 0xE89AA0, 0xFFE0C8, 0x7C5E96, 0x2A1E48, 0.34f, 0.44f, 0.055f, 5, 131},
    {H, true, 0x2F6F6A, 0xBFD9A8, 0xFFF5CF, 0x4C8A78, 0x143A36, 0.78f, 0.34f, 0.045f, 6, 139}, {H, true, 0x10141C, 0x3E5C86, 0xFFFFFF, 0x2E4668, 0x07090D, 0.28f, 0.24f, 0.030f, 6, 149},
    {H, true, 0x140E12, 0xB0503E, 0xFFD0A0, 0x6E2F30, 0x0A0608, 0.56f, 0.48f, 0.060f, 5, 151}, {H, true, 0x0C0C0E, 0x4A4A52, 0xFFFFFF, 0x34343A, 0x060607, 0.70f, 0.22f, 0.030f, 6, 157}};
constexpr Scene kHillsDark[] = {
    {H, false, 0x0A1230, 0x31406E, 0xF2EBD3, 0x2B3963, 0x060A18, 0.72f, 0.24f, 0.030f, 6, 12}, {H, false, 0x1B1033, 0x8C3B4C, 0xFFB36B, 0x5A2C4B, 0x0D0714, 0.40f, 0.48f, 0.055f, 5, 24},
    {H, false, 0x071C20, 0x1E5A59, 0xDDF4E5, 0x184846, 0x030C0D, 0.28f, 0.24f, 0.028f, 6, 38}, {H, false, 0x130D2A, 0x4C3A86, 0xE8DCFF, 0x392B68, 0x080512, 0.62f, 0.26f, 0.034f, 5, 42},
    {H, false, 0x1A120E, 0x8A4A22, 0xFFC27A, 0x5C321C, 0x0E0806, 0.55f, 0.50f, 0.060f, 4, 60}, {H, false, 0x101419, 0x3B4650, 0xE9EEF2, 0x2D363F, 0x07090B, 0.80f, 0.22f, 0.028f, 6, 68},
    {H, false, 0x0B1A12, 0x2C5738, 0xF3F0C9, 0x21452C, 0x050B07, 0.22f, 0.26f, 0.032f, 6, 74}, {H, false, 0x09182B, 0x2E6E93, 0xCFEFFF, 0x20506F, 0x040A12, 0.48f, 0.30f, 0.036f, 5, 90},
    {H, false, 0x10104A, 0xC2417E, 0xFFD59A, 0x6A2A72, 0x0B0722, 0.50f, 0.50f, 0.075f, 5, 98}, {H, false, 0x06263A, 0x1FA39A, 0xE6FFF4, 0x12605F, 0x031018, 0.30f, 0.26f, 0.034f, 6, 102},
    {H, false, 0x2A0A2E, 0xE0633A, 0xFFE08A, 0x7E2A3E, 0x12060F, 0.68f, 0.50f, 0.065f, 5, 108}, {H, false, 0x081C40, 0x5B7BE0, 0xEAF0FF, 0x2F4A9E, 0x050B1E, 0.24f, 0.24f, 0.032f, 6, 114},
    // Dawn: a little lighter than the night.
    {H, false, 0x5F76A6, 0xDDBBC6, 0xFFF1DC, 0x7E8BB6, 0x34426A, 0.66f, 0.38f, 0.050f, 6, 128}, {H, false, 0x776A9E, 0xE5B3A8, 0xFFEBD0, 0x917DAE, 0x40355F, 0.36f, 0.42f, 0.055f, 5, 132},
    {H, false, 0x5C8F8C, 0xD0D8B6, 0xFFF8DA, 0x739D94, 0x264B4B, 0.26f, 0.32f, 0.045f, 6, 140}, {H, false, 0x7F8D9E, 0xC9D1DA, 0xFFFFFF, 0x92A0B0, 0x404B58, 0.76f, 0.28f, 0.040f, 6, 150},
    {H, false, 0x9A7674, 0xE3C2A2, 0xFFEFD2, 0xA47E7B, 0x4C3340, 0.54f, 0.44f, 0.060f, 5, 152}, {H, false, 0x4C6E9C, 0xC3CFDC, 0xFFFFFF, 0x6A89AE, 0x2A4063, 0.44f, 0.30f, 0.045f, 5, 158}};
// Light ones have clouds in the colours of the layers, dark ones stars and northern lights.
constexpr Scene kSkyLight[] = {
    {S, true, 0x8FC1EE, 0xE9F4FC, 0xFFFFFF, 0xFFFFFF, 0xD5E5F3, 0.74f, 0.24f, 0.045f, 1, 5},  {S, true, 0xF2B8A0, 0xFDEBD2, 0xFFFDF4, 0xFFF1E4, 0xF0C3B6, 0.30f, 0.62f, 0.060f, 1, 17},
    {S, true, 0xB9B4E8, 0xF9E3EE, 0xFFFFFF, 0xFFF6FB, 0xD9C8EA, 0.66f, 0.56f, 0.050f, 1, 29}, {S, true, 0x9BD8DD, 0xF1FAF3, 0xFFFFFF, 0xFFFFFF, 0xCDE9E6, 0.25f, 0.24f, 0.040f, 1, 31},
    {S, true, 0xF7D79A, 0xFFF6E0, 0xFFFFFF, 0xFFFBEF, 0xF3D9AE, 0.52f, 0.46f, 0.065f, 1, 43}, {S, true, 0xC9D3DD, 0xF5F7F9, 0xFFFFFF, 0xFFFFFF, 0xDCE2E8, 0.80f, 0.30f, 0.000f, 1, 53},
    {S, true, 0x4FA3EE, 0xFFDDB8, 0xFFFFFF, 0xFFF3E6, 0xF3B894, 0.70f, 0.58f, 0.055f, 1, 71},  {S, true, 0xF08FA8, 0xFFE2AA, 0xFFFBE8, 0xFFE3D6, 0xE0899C, 0.34f, 0.50f, 0.060f, 1, 79},
    // Painted as by day or as by night, whatever theme they are for: dusk, and a black sky.
    {S, true, 0x2E4A78, 0xDE9E80, 0xFFDCB0, 0x94829E, 0x3E4668, 0.64f, 0.60f, 0.050f, 1, 83},  {S, true, 0x3A2E5E, 0xC8688A, 0xFFC8A8, 0x80608F, 0x2E2450, 0.30f, 0.56f, 0.000f, 1, 103},
    {S, false, 0x040506, 0x14161C, 0xB8C4D8, 0x0C0D10, 0x030304, 0.74f, 0.24f, 0.026f, 2, 109}, {S, false, 0x05060E, 0x1B2A55, 0x62B8FF, 0x0A1022, 0x030409, 0.26f, 0.22f, 0.000f, 2, 121}};
constexpr Scene kSkyDark[] = {
    {S, false, 0x050918, 0x101D3D, 0x35D6A0, 0x0B1228, 0x03050C, 0.76f, 0.22f, 0.022f, 2, 6},  {S, false, 0x0A0618, 0x25103F, 0xB45CF0, 0x180B2B, 0x05030B, 0.22f, 0.24f, 0.000f, 2, 18},
    {S, false, 0x04121A, 0x0C3344, 0x4FC3F7, 0x0A2430, 0x02080B, 0.68f, 0.20f, 0.018f, 2, 30}, {S, false, 0x140711, 0x3E1430, 0xFF6F91, 0x2A0E21, 0x090308, 0.30f, 0.26f, 0.000f, 2, 32},
    {S, false, 0x06130C, 0x123823, 0x9BE15D, 0x0D2517, 0x030805, 0.80f, 0.28f, 0.020f, 2, 44}, {S, false, 0x0A0C10, 0x1E242E, 0x8FA3BF, 0x151A21, 0x040506, 0.50f, 0.24f, 0.026f, 2, 54},
    {S, false, 0x07102E, 0x243A86, 0x6FF0FF, 0x101C46, 0x050916, 0.24f, 0.22f, 0.024f, 2, 72},  {S, false, 0x1A0628, 0x6A1E58, 0xFFB057, 0x340D33, 0x0D0313, 0.72f, 0.26f, 0.000f, 2, 80},
    {S, true, 0x46608F, 0xDDA9A2, 0xFFEBCF, 0xB09FBC, 0x566390, 0.66f, 0.56f, 0.045f, 1, 84},  {S, true, 0x5D528C, 0xE0A296, 0xFFDFC4, 0xA48BB4, 0x4F4478, 0.32f, 0.54f, 0.000f, 1, 104},
    {S, true, 0x4D7F8E, 0xC4CFB4, 0xFFF6DA, 0xA9C0B4, 0x547F84, 0.76f, 0.40f, 0.045f, 1, 110}, {S, true, 0x6B7784, 0xBAC2CA, 0xFFFFFF, 0xC4CBD2, 0x75808C, 0.50f, 0.30f, 0.000f, 1, 122}};
constexpr Scene kWavesLight[] = {
    {W, true, 0xF7FBFF, 0, 0, 0xDCEBFA, 0x7FB2E5, 0, 0, 0, 6, 3},  {W, true, 0xFFF9F3, 0, 0, 0xFFE4CF, 0xF29B76, 0, 0, 0, 6, 13}, {W, true, 0xF7FDFA, 0, 0, 0xD7F1E4, 0x6EC2A0, 0, 0, 0, 6, 27},
    {W, true, 0xFCF9FF, 0, 0, 0xE9DFFB, 0xA488DD, 0, 0, 0, 6, 39}, {W, true, 0xFFF8FA, 0, 0, 0xFCDCE5, 0xE8839F, 0, 0, 0, 6, 47}, {W, true, 0xFBFBFC, 0, 0, 0xE6EAEE, 0x9DA9B6, 0, 0, 0, 6, 61},
    {W, true, 0xF2FAFF, 0, 0, 0xBFE4F8, 0x2C7BD6, 0, 0, 0, 6, 69},  {W, true, 0xFFF6E6, 0, 0, 0xFFD98A, 0xF0643C, 0, 0, 0, 6, 77},
    {W, false, 0x8FB8DC, 0, 0, 0x5F8DBA, 0x1B3A5C, 0, 0, 0, 6, 85}, {W, false, 0xE0A0B4, 0, 0, 0xA9648E, 0x38224E, 0, 0, 0, 6, 93},
    {W, false, 0x060607, 0, 0, 0x131316, 0x3A3A42, 0, 0, 0, 6, 105}, {W, false, 0x08070A, 0, 0, 0x1C0F14, 0xD0482A, 0, 0, 0, 6, 117}};
constexpr Scene kWavesDark[] = {
    {W, false, 0x070B14, 0, 0, 0x0E1E3C, 0x1F5FAE, 0, 0, 0, 6, 4},  {W, false, 0x120908, 0, 0, 0x34160F, 0xB04A22, 0, 0, 0, 6, 14}, {W, false, 0x06100E, 0, 0, 0x0D2C27, 0x1B7F6B, 0, 0, 0, 6, 28},
    {W, false, 0x0D0816, 0, 0, 0x23133F, 0x6B3FB8, 0, 0, 0, 6, 40}, {W, false, 0x14070D, 0, 0, 0x3A1022, 0xA82D5B, 0, 0, 0, 6, 48}, {W, false, 0x0B0C0E, 0, 0, 0x1C2025, 0x4A5563, 0, 0, 0, 6, 62},
    {W, false, 0x0A0620, 0, 0, 0x2A1470, 0xE0409A, 0, 0, 0, 6, 70}, {W, false, 0x04141C, 0, 0, 0x0A4A5A, 0x2EE0B0, 0, 0, 0, 6, 78},
    {W, false, 0xB9CBE4, 0, 0, 0x8FA8CC, 0x3C5682, 0, 0, 0, 6, 86}, {W, false, 0xE2C3CC, 0, 0, 0xB898B8, 0x584A80, 0, 0, 0, 6, 94},
    {W, false, 0xC8DCCB, 0, 0, 0x8FB3A6, 0x33605C, 0, 0, 0, 6, 106}, {W, false, 0xC2C9D1, 0, 0, 0x98A3AF, 0x485360, 0, 0, 0, 6, 118}};

constexpr std::wstring_view kNames[kSceneKinds] = {L"hills", L"sky", L"waves"};

}  // namespace

std::span<const Scene> scenes(SceneKind kind, bool light) {
    switch (kind) {
    case SceneKind::hills: return light ? std::span<const Scene>(kHillsLight) : std::span<const Scene>(kHillsDark);
    case SceneKind::sky: return light ? std::span<const Scene>(kSkyLight) : std::span<const Scene>(kSkyDark);
    default: return light ? std::span<const Scene>(kWavesLight) : std::span<const Scene>(kWavesDark);
    }
}

std::wstring scene_choice_text(SceneKind kind, bool light, int index) {
    return L"scene:" + std::wstring(kNames[static_cast<int>(kind)]) + (light ? L":light:" : L":dark:") + std::to_wstring(index);
}

const Scene* chosen_scene(std::wstring_view choice) {
    if (!choice.starts_with(L"scene:")) return nullptr;
    for (int kind = 0; kind < kSceneKinds; ++kind) {
        for (const bool light : {true, false}) {
            const auto all = scenes(static_cast<SceneKind>(kind), light);
            for (int i = 0; i < static_cast<int>(all.size()); ++i) {
                if (choice == scene_choice_text(static_cast<SceneKind>(kind), light, i)) return &all[i];
            }
        }
    }
    return nullptr;
}

Painting::Painting(const Scene& scene, int width) : scene_(scene), width_(std::max(width, 1)) {
    const float shift = static_cast<float>(scene.seed) * 7.31f;
    for (int layer = 0; layer < scene.layers; ++layer) {
        const float place = scene.layers > 1 ? static_cast<float>(layer) / (scene.layers - 1) : 1.0f;  // 0 far, 1 near
        std::vector<float>& edge = edges_.emplace_back(width_);
        for (int column = 0; column < width_; ++column) {
            const float x = static_cast<float>(column) / width_;
            if (scene.kind == SceneKind::waves) {
                const float turn = 2.4f + layer * 0.35f;
                edge[column] = 0.16f + place * 0.68f + 0.10f * std::sin(x * turn + shift + layer * 1.1f) + 0.045f * std::sin(x * turn * 2.1f + shift * 1.7f + layer * 2.3f);
            } else {
                // Far ridges are higher up and rougher, near ones low and calm.
                const float rough = scene.kind == SceneKind::sky ? 0.16f : 0.30f - place * 0.10f;
                const float base = scene.kind == SceneKind::sky ? 0.88f + place * 0.06f : 0.52f + place * 0.36f;
                edge[column] = base + rough * (0.5f - layered_noise(x * (2.2f + place * 1.6f) + shift + layer * 13.7f, layer * 5.1f, scene.seed + layer * 31, 6)) ;
            }
        }
    }
}

unsigned Painting::at(float across, float down) const {
    const int column = std::clamp(static_cast<int>(std::lround(across * width_)), 0, width_ - 1);
    switch (scene_.kind) {
    case SceneKind::hills: return hills(across, down, column);
    case SceneKind::sky: return sky(across, down, column);
    default: return waves(down, column);
    }
}

unsigned Painting::hills(float across, float down, int column) const {
    Colour colour = between(scene_.top, scene_.bottom, smooth(down / 0.72f));
    const float dx = (across - scene_.x) * 16 / 9, dy = down - scene_.y, distance = std::sqrt(dx * dx + dy * dy);
    const float glow = std::clamp(1 - distance / 0.55f, 0.0f, 1.0f);
    colour.lay(Colour(scene_.light_colour), glow * glow * 0.45f);
    colour.lay(Colour(scene_.light_colour), std::clamp((scene_.size - distance) * width_ * 9 / 16 + 0.5f, 0.0f, 1.0f) * 0.95f);
    for (int layer = 0; layer < scene_.layers; ++layer) {
        const float below = down - edges_[layer][column];
        const float share = std::clamp(below * width_ * 9 / 16 + 0.5f, 0.0f, 1.0f);
        if (share <= 0) continue;
        Colour ridge = between(scene_.far_layer, scene_.near_layer, static_cast<float>(layer) / std::max(scene_.layers - 1, 1));
        // Mist gathers at the foot of each but the nearest.
        if (layer + 1 < scene_.layers) ridge.lay(Colour(scene_.bottom), smooth(below / 0.30f) * 0.38f);
        colour.lay(ridge, share);
    }
    return colour.value();
}

unsigned Painting::waves(float down, int column) const {
    Colour colour(scene_.top);
    for (int layer = 0; layer < scene_.layers; ++layer) {
        const float below = down - edges_[layer][column];
        if (below < 0) {  // the shadow the next sheet throws upwards
            colour.lay(Colour(0x000000), std::clamp(1 + below / 0.045f, 0.0f, 1.0f) * (scene_.light ? 0.07f : 0.28f));
            continue;
        }
        Colour sheet = between(scene_.far_layer, scene_.near_layer, static_cast<float>(layer + 1) / scene_.layers);
        sheet.lay(Colour(0xFFFFFF), std::clamp(1 - below / 0.16f, 0.0f, 1.0f) * (scene_.light ? 0.22f : 0.06f));
        colour.lay(sheet, std::clamp(below * width_ * 9 / 16 + 0.5f, 0.0f, 1.0f));
    }
    return colour.value();
}

unsigned Painting::sky(float across, float down, int column) const {
    Colour colour = between(scene_.top, scene_.bottom, down);
    const float wide = across * 16 / 9;
    const float dx = wide - scene_.x * 16 / 9, dy = down - scene_.y, distance = std::sqrt(dx * dx + dy * dy);
    if (scene_.light) {
        const float glow = std::clamp(1 - distance / 0.7f, 0.0f, 1.0f);
        colour.lay(Colour(scene_.light_colour), glow * glow * 0.5f);
        if (scene_.size > 0) colour.lay(Colour(scene_.light_colour), smooth((scene_.size - distance) / 0.006f + 0.5f) * 0.9f);
        // Clouds, thicker further down, with a darker underside.
        const float thick = layered_noise(wide * 2.1f + scene_.seed, down * 4.6f, scene_.seed, 6);
        const float over = layered_noise(wide * 2.1f + scene_.seed, (down - 0.03f) * 4.6f, scene_.seed, 6);
        const float share = smooth((thick - 0.60f + down * 0.18f) / 0.26f);
        colour.lay(between(scene_.far_layer, scene_.near_layer, std::clamp((over - thick) * 4 + 0.35f, 0.0f, 1.0f)), share * 0.9f);
        return colour.value();
    }
    // Northern lights: curtains hanging from a wavy line.
    const float bend = 0.42f + 0.13f * std::sin(wide * 2.3f + scene_.seed) + 0.05f * std::sin(wide * 5.9f + scene_.seed * 2.0f);
    const float above = bend - down;
    const float curtain = above > 0 ? std::exp(-above * 5.5f) : std::exp(above * 26);
    const float folds = 0.45f + 0.55f * noise(wide * 13 + 3 * std::sin(down * 3), down * 0.7f, scene_.seed + 9);
    colour.lay(Colour(scene_.light_colour), std::clamp(curtain * folds * (0.35f + 0.65f * noise(wide * 1.7f, 0.5f, scene_.seed + 5)), 0.0f, 1.0f) * 0.62f);
    // Stars, each at a place of its own in a grid.
    constexpr float kCell = 0.028f;
    const int cx = static_cast<int>(wide / kCell), cy = static_cast<int>(down / kCell);
    const float chance = random_at(cx, cy, scene_.seed + 77);
    if (chance > 0.62f) {
        const float sx = (cx + 0.2f + 0.6f * random_at(cx, cy, scene_.seed + 78)) * kCell, sy = (cy + 0.2f + 0.6f * random_at(cx, cy, scene_.seed + 79)) * kCell;
        const float bright = random_at(cx, cy, scene_.seed + 80), radius = 0.0007f + 0.0014f * bright * bright;
        const float far_off = std::sqrt((wide - sx) * (wide - sx) + (down - sy) * (down - sy));
        colour.lay(Colour(0xFFFFFF), std::clamp((radius - far_off) / 0.0008f + 0.5f, 0.0f, 1.0f) * (0.35f + 0.6f * bright));
    }
    if (scene_.size > 0) {
        const float glow = std::clamp(1 - distance / 0.2f, 0.0f, 1.0f);
        colour.lay(Colour(0xF4F1E4), glow * glow * 0.16f);
        colour.lay(Colour(0xF4F1E4), std::clamp((scene_.size - distance) * width_ * 9 / 16 + 0.5f, 0.0f, 1.0f));
    }
    for (int layer = 0; layer < scene_.layers; ++layer) {
        const float share = std::clamp((down - edges_[layer][column]) * width_ * 9 / 16 + 0.5f, 0.0f, 1.0f);
        colour.lay(Colour(layer + 1 < scene_.layers ? scene_.far_layer : scene_.near_layer), share);
    }
    return colour.value();
}

}  // namespace monilux
