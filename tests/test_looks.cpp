#include <doctest.h>

#include <algorithm>
#include <set>

#include "core/looks.h"

using namespace monilux;

namespace {
unsigned sum(unsigned colour) { return (colour >> 16) + (colour >> 8 & 0xFF) + (colour & 0xFF); }
}  // namespace

TEST_CASE("most drawn pictures are light or dark everywhere, as their theme") {
    for (const bool light : {true, false}) {
        const std::vector<int> order = blend_order(light);
        REQUIRE(order.size() == blends(light).size());
        CHECK(std::set<int>(order.begin(), order.end()).size() == order.size());  // each once
        CHECK(*std::ranges::max_element(order) + 1 == static_cast<int>(order.size()));
        for (std::size_t i = 0; i < order.size(); ++i) {
            CAPTURE(i);
            unsigned low = 765, high = 0;
            for (float down = 0; down <= 1; down += 0.125f) {
                for (float across = 0; across <= 1; across += 0.125f) {
                    const unsigned brightness = sum(blend_pixel(blends(light)[order[i]], across, down));
                    low = std::min(low, brightness);
                    high = std::max(high, brightness);
                }
            }
            // The last six are the others: dark ones for a light theme, lighter ones for a dark one.
            if (i + 6 < order.size()) CHECK((light ? low > 450 : high < 480));
            else CHECK((light ? high < 600 : low > 250));
        }
    }
}

TEST_CASE("a picture chosen in an earlier version is still the same") {
    CHECK(blends(true)[8].from == 0xFFDFB8);
    CHECK(blends(false)[0].from == 0x0B1026);
    CHECK(blends(false)[30].upper == 0x2F3639);
}

TEST_CASE("a chosen wallpaper is told apart by its text") {
    CHECK(chosen_colour(colour_choice_text(0x0A1B2C)) == 0x0A1B2Cu);
    CHECK_FALSE(chosen_colour(L"#12345"));
    CHECK_FALSE(chosen_colour(L"#12345G"));
    CHECK_FALSE(chosen_colour(LR"(D:\a.jpg)"));
    for (const bool light : {true, false}) {
        for (int i = 0; i < static_cast<int>(blends(light).size()); ++i) CHECK(chosen_blend(blend_choice_text(light, i)) == &blends(light)[i]);
    }
    for (const wchar_t* text : {L"", L"blend:light:", L"blend:light:77", L"blend:dark:x", L"blend:dark:111", LR"(D:\blend:dark:1)"}) CHECK_FALSE(chosen_blend(text));
}

TEST_CASE("the pictures chosen last are kept, each once and not endlessly") {
    std::wstring recent;
    for (int i = 0; i < 20; ++i) recent = with_recent(recent, L"D:\\" + std::to_wstring(i) + L".jpg");
    CHECK(recent_pictures(recent).size() == 12);
    CHECK(recent_pictures(recent).front() == L"D:\\19.jpg");
    recent = with_recent(recent, L"D:\\15.jpg");
    CHECK(recent_pictures(recent).size() == 12);
    CHECK(recent_pictures(recent).front() == L"D:\\15.jpg");
    CHECK(recent_pictures(L"").empty());
}

TEST_CASE("the shades of an accent go from light to dark around it") {
    std::set<unsigned> seen;
    for (const unsigned colour : accents()) {
        CHECK(seen.insert(colour).second);
        const auto bytes = accent_palette(colour);
        const auto shade = [&](int i) { return static_cast<unsigned>(bytes[i * 4] << 16 | bytes[i * 4 + 1] << 8 | bytes[i * 4 + 2]); };
        CHECK(shade(3) == colour);
        for (int i = 1; i < 7; ++i) CHECK(sum(shade(i)) < sum(shade(i - 1)));
    }
}

TEST_CASE("a pointer scheme gives a file for each pointer, empty ones too") {
    const auto files = pointer_files(LR"(a.cur,b.cur,c.ani,d.ani,,,g.cur,h.cur,i.cur,j.cur,k.cur,l.cur,m.cur,n.cur,o.cur,p.cur,q.cur,@main.cpl,-1020)");
    REQUIRE(files.size() == kPointers);
    CHECK(files[0] == L"a.cur");
    CHECK(files[4].empty());
    CHECK(files[16] == L"q.cur");
    const auto old = pointer_files(L"a.cur,b.cur,@main.cpl,-1");
    REQUIRE(old.size() == kPointers);
    CHECK(old[1] == L"b.cur");
    CHECK(old[2].empty());
    CHECK(parted(joined(old)) == old);
}

TEST_CASE("an automatic change of the theme waits for what the user asked it to") {
    ThemeChange change;
    change.now = 1000;
    CHECK(theme_wait(change) == 0);
    change.wanted_unused = 300;
    change.unused = 120;
    CHECK(theme_wait(change) == 180);
    change.unused = 300;
    CHECK(theme_wait(change) == 0);
    change.playing = true;
    CHECK(theme_wait(change) == 60);
    change.postponed = 4600;
    CHECK(theme_wait(change) == 3600);
    change.by_hand = true;
    CHECK(theme_wait(change) == 0);
}

TEST_CASE("the sample shows the accent where Windows does") {
    AccentSample sample;
    sample.colour = 0xF7630C;
    CHECK(sample_pixel(sample, 0.18f, 0.18f) == 0x202020);  // the title of a dark window
    CHECK(sample_pixel(sample, 0.02f, 0.98f) == 0x1C1C1C);
    sample.on_titles = sample.on_taskbar = true;
    CHECK(sample_pixel(sample, 0.6f, 0.15f) == 0xF7630C);
    CHECK(sample_pixel(sample, 0.02f, 0.98f) != 0x1C1C1C);
    sample.light_bar = true;  // a light taskbar stays as it is, as in Windows
    CHECK(sample_pixel(sample, 0.02f, 0.98f) == 0xEEEEEE);
}

TEST_CASE("a colour stays the same by way of its hue") {
    for (unsigned r = 0; r < 256; r += 15) {
        for (unsigned g = 0; g < 256; g += 15) {
            for (unsigned b = 0; b < 256; b += 15) {
                const unsigned colour = r << 16 | g << 8 | b;
                if (colour_of(hue_of(colour)) != colour) FAIL(colour);
            }
        }
    }
    for (const unsigned colour : accents()) CHECK(colour_of(hue_of(colour)) == colour);
    CHECK(colour_of({0, 1, 1}) == 0xFF0000);
    CHECK(colour_of({1, 1, 1}) == 0xFF0000);
    CHECK(colour_of({1 / 3.0f, 1, 1}) == 0x00FF00);
    CHECK(colour_of({0.5f, 0, 1}) == 0xFFFFFF);
    CHECK(colour_of({0.5f, 1, 0}) == 0x000000);
}
