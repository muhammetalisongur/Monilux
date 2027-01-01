#include <doctest.h>

#include <set>

#include "core/scenes.h"

using namespace monilux;

TEST_CASE("every drawn scene has a name of its own and most suit their theme") {
    std::set<std::wstring> names;
    for (int kind = 0; kind < kSceneKinds; ++kind) {
        for (const bool light : {true, false}) {
            const auto all = scenes(static_cast<SceneKind>(kind), light);
            const int others = kind == 0 ? 6 : 4;  // the last ones: dusk and black by day, dawn by night
            for (int i = 0; i < static_cast<int>(all.size()); ++i) {
                const std::wstring name = scene_choice_text(static_cast<SceneKind>(kind), light, i);
                CHECK(names.insert(name).second);
                CHECK(chosen_scene(name) == &all[i]);
                CHECK(all[i].kind == static_cast<SceneKind>(kind));
                const Painting painting(all[i], 160);
                long long sum = 0;
                for (int y = 0; y < 18; ++y) {
                    for (int x = 0; x < 32; ++x) {
                        const unsigned colour = painting.at(x / 32.0f, y / 18.0f);
                        sum += (colour >> 16) + (colour >> 8 & 0xFF) + (colour & 0xFF);
                    }
                }
                const long long mean = sum / (18 * 32 * 3);
                CAPTURE(kind);
                CAPTURE(i);
                if (i + others < static_cast<int>(all.size())) CHECK((light ? mean > 150 : mean < 100));
                else CHECK((light ? mean < 130 : mean > 120 && mean < 170));
            }
        }
    }
    for (const wchar_t* text : {L"", L"scene:", L"scene:hills:light:99", L"scene:hills:light:0x", L"blend:light:0"}) CHECK_FALSE(chosen_scene(text));
}

TEST_CASE("a scene can be asked for at its very edges") {
    const Painting painting(scenes(SceneKind::hills, true).front(), 1);
    CHECK(painting.at(0, 0) != painting.at(1, 1));
}
