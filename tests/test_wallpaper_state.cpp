#include <doctest.h>

#include <set>

#include "core/transfer.h"
#include "core/wallpaper_state.h"

using namespace monilux;

TEST_CASE("the wallpaper from before comes back as it was") {
    Wallpaper two;
    two.pictures = {{LR"(\\?\DISPLAY#AAA0001#1#{g})", LR"(D:\Pictures\one = 1.jpg)"}, {LR"(\\?\DISPLAY#BBB0002#2#{g})", LR"(D:\Pictures\two.png)"}};
    const auto back = parse_wallpaper(wallpaper_text(two));
    REQUIRE(back);
    CHECK(back->pictures == two.pictures);

    Wallpaper slides;
    slides.folder = LR"(D:\Slides)";
    slides.minutes = 10;
    slides.shuffle = true;
    slides.colour = 0x0A1B2C;
    slides.layout = 4;
    const auto turning = parse_wallpaper(wallpaper_text(slides));
    REQUIRE(turning);
    CHECK(turning->folder == slides.folder);
    CHECK(turning->minutes == 10);
    CHECK(turning->shuffle);
    CHECK(turning->colour == 0x0A1B2C);
    CHECK(turning->layout == 4);
    CHECK(back->layout == -1);

    const auto plain = parse_wallpaper(wallpaper_text({}));
    REQUIRE(plain);
    CHECK(plain->pictures.empty());
    CHECK(plain->folder.empty());
}

TEST_CASE("a damaged note of the wallpaper is no wallpaper") {
    for (const wchar_t* text : {L"", L"000000", L"colour", L"00000|colour", L"00000G|colour", L"000000|pictures", L"000000|pictures|a", L"000000|pictures|a|b|c",
                                L"000000|slides|x|1|D:\\a", L"000000|slides|10|1|", L"000000|colour|x", L"000000:|colour", L"000000:6|colour", L"0000004|colour"}) {
        CHECK_FALSE(parse_wallpaper(text));
    }
}

TEST_CASE("an update does not put the same wallpaper there again") {
    Settings used;
    used.set("wallpaper", "mode", "own");
    used.set("theme", "mode", "auto");
    used.set("theme", "applied", "dark");
    migrate_wallpaper(used);
    CHECK(used.get("wallpaper", "applied") == "dark");
    used.set("theme", "applied", "light");
    migrate_wallpaper(used);  // once
    CHECK(used.get("wallpaper", "applied") == "dark");

    Settings ready;
    ready.set("wallpaper", "mode", "windows");
    ready.set("wallpaper", "light", "D:\\left over.jpg");
    ready.set("theme", "applied", "light");
    migrate_wallpaper(ready);
    CHECK(ready.get("wallpaper", "mode") == "own");
    CHECK(ready.get("wallpaper", "light").empty());
    CHECK(ready.get("wallpaper", "applied") == "light");

    Settings none;
    migrate_wallpaper(none);
    CHECK(none.get("wallpaper", "applied").empty());
}

TEST_CASE("most colours to choose from are as light or dark as their theme, each once") {
    for (const bool light : {true, false}) {
        std::set<unsigned> seen;
        for (const unsigned colour : plain_colours(light)) {
            const unsigned sum = (colour >> 16) + (colour >> 8 & 0xFF) + (colour & 0xFF);
            if (seen.size() < 15) CHECK((light ? sum > 550 : sum < 220));
            else CHECK((light ? sum < 400 : sum > 400 && sum < 540));  // a few of the other kind
            CHECK(seen.insert(colour).second);
            CHECK(parse_colour(colour_text(colour)) == colour);
        }
    }
}

TEST_CASE("a picture lies on its screen as Windows would lay it") {
    const auto is = [](Placement p, int x, int y, int width, int height) { return p.x == x && p.y == y && p.width == width && p.height == height; };
    CHECK(is(placed_picture(kLayoutFit, 1000, 1000, 1920, 1080), 420, 0, 1080, 1080));
    CHECK(is(placed_picture(kLayoutFill, 1000, 1000, 1920, 1080), 0, -420, 1920, 1920));
    CHECK(is(placed_picture(kLayoutStretch, 1000, 1000, 1920, 1080), 0, 0, 1920, 1080));
    CHECK(is(placed_picture(kLayoutCenter, 1000, 500, 1920, 1080), 460, 290, 1000, 500));
    CHECK(is(placed_picture(kLayoutCenter, 4000, 2000, 1920, 1080), -1040, -460, 4000, 2000));
    CHECK(is(placed_picture(kLayoutTile, 300, 200, 1920, 1080), 0, 0, 300, 200));
    CHECK(placed_picture(kLayoutFit, 5000, 1, 1920, 1080).height == 1);
    CHECK(placed_picture(kLayoutFit, 0, 0, 1920, 1080).width == 0);
}

TEST_CASE("the solid colours of Windows are all there, each once") {
    CHECK(std::set<unsigned>(windows_colours().begin(), windows_colours().end()).size() == 24);
}

TEST_CASE("the wallpaper from before stays on its computer") {
    Settings settings;
    settings.set("general", "language", "en");
    settings.set("wallpaper", "mode", "windows");
    settings.set("wallpaper", "applied", "dark");
    settings.set("wallpaper", "before", "colour");
    const auto other = import_settings(export_settings(settings));
    REQUIRE(other);
    CHECK(other->get("wallpaper", "before").empty());
    CHECK(other->get("wallpaper", "applied") == "again");
    CHECK_FALSE(settings_differ(settings, *other));
}

TEST_CASE("what rested without a theme stays off after the update") {
    const auto used = [](const char* theme) {
        Settings settings;
        settings.set("general", "language", "en");
        if (*theme) settings.set("theme", "mode", theme);
        settings.set("wallpaper", "mode", "own");
        settings.set("wallpaper", "light", "D:\\mine.jpg");
        settings.set("accent", "on", "1");
        settings.set("pointers", "on", "1");
        return settings;
    };
    for (const char* theme : {"", "leave"}) {
        Settings settings = used(theme);
        migrate_looks(settings);
        CHECK(settings.get("wallpaper", "mode") == "leave");
        CHECK(settings.get("wallpaper", "light") == "D:\\mine.jpg");  // there again when it is turned on
        CHECK(settings.get_int("accent", "on", 0) == 0);
        CHECK(settings.get_int("pointers", "on", 0) == 0);
        // Turned on afterwards it stays on, also over a start, an export and an import.
        settings.set("wallpaper", "mode", "slides");
        settings.set("accent", "on", "1");
        auto other = import_settings(export_settings(settings));
        REQUIRE(other);
        migrate_looks(*other);
        CHECK(other->get("wallpaper", "mode") == "slides");
        CHECK(other->get_int("accent", "on", 0) == 1);
        CHECK_FALSE(settings_differ(settings, *other));
    }
    for (const char* theme : {"auto", "light", "dark"}) {
        Settings settings = used(theme);
        migrate_looks(settings);
        CHECK(settings.get("wallpaper", "mode") == "own");
        CHECK(settings.get_int("accent", "on", 0) == 1);
        CHECK(settings.get_int("pointers", "on", 0) == 1);
    }
}

TEST_CASE("a file of an earlier version is compared as it will be") {
    Settings old;
    old.set("general", "language", "en");
    old.set("accent", "on", "1");
    Settings now = old;
    migrate_looks(now);
    CHECK_FALSE(settings_differ(now, old));
    now.set("accent", "on", "1");
    CHECK(settings_differ(now, old));
}
