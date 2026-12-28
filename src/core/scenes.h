#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace monilux {

// Pictures Monilux draws itself, so that none has to be shipped or fetched.
enum class SceneKind { hills, sky, waves };
inline constexpr int kSceneKinds = 3;

// All colours are 0xRRGGBB.
struct Scene {
    SceneKind kind = SceneKind::hills;
    bool light = false;
    unsigned top = 0, bottom = 0;     // of the sky, or behind the waves
    unsigned light_colour = 0;        // of the sun, the moon or the northern lights
    unsigned far_layer = 0, near_layer = 0;  // hills, waves, clouds
    float x = 0.5f, y = 0.4f, size = 0.05f;  // of the sun or the moon, size 0 for none
    int layers = 5;
    unsigned seed = 1;
};

std::span<const Scene> scenes(SceneKind kind, bool light);
std::wstring scene_choice_text(SceneKind kind, bool light, int index);  // "scene:hills:light:0"
const Scene* chosen_scene(std::wstring_view choice);                     // null when it is something else

// One picture of a scene, `width` pixels wide and 16 to 9. The outlines are worked out once.
class Painting {
public:
    Painting(const Scene& scene, int width);
    unsigned at(float across, float down) const;  // both from 0 to 1

private:
    unsigned hills(float across, float down, int column) const;
    unsigned waves(float down, int column) const;
    unsigned sky(float across, float down, int column) const;

    Scene scene_;
    int width_;
    std::vector<std::vector<float>> edges_;  // by layer, then by column: how far down it begins
};

}  // namespace monilux
