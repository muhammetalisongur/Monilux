#include <doctest.h>

#include "core/profiles.h"

using namespace monilux;

TEST_CASE("a new installation has three profiles") {
    CHECK(profile_ids(Settings{}) == std::vector<int>{1, 2, 3});
}

TEST_CASE("profiles are added and removed, and an id is not used again") {
    Settings settings;
    CHECK(add_profile(settings) == 4);
    remove_profile(settings, 4);
    CHECK(profile_ids(settings) == std::vector<int>{1, 2, 3});
    CHECK(add_profile(settings) == 5);
}

TEST_CASE("removing every profile leaves none") {
    Settings settings;
    for (const int id : {1, 2, 3}) remove_profile(settings, id);
    CHECK(profile_ids(settings).empty());
}

TEST_CASE("broken and repeated ids are skipped") {
    Settings settings;
    settings.set("profiles", "ids", "2,x,,2,-1,7");
    CHECK(profile_ids(settings) == std::vector<int>{2, 7});
}

TEST_CASE("a profile keeps only what was set for a monitor") {
    Settings settings;
    CHECK_FALSE(profile_has_content(settings, 1));
    CHECK_FALSE(profile_monitor(settings, 1, "a").touches());
    ProfileMonitor wanted;
    wanted.level = 40;
    wanted.input = 17;
    set_profile_monitor(settings, 1, "a", wanted);
    CHECK(profile_has_content(settings, 1));
    const ProfileMonitor read = profile_monitor(settings, 1, "a");
    CHECK(read.level == 40);
    CHECK(read.input == 17);
    CHECK_FALSE(read.contrast);
    CHECK_FALSE(read.off);
    set_profile_monitor(settings, 1, "a", ProfileMonitor{});
    CHECK_FALSE(profile_monitor(settings, 1, "a").touches());
}

TEST_CASE("one screen always stays on") {
    CHECK(keep_one_on({true, true, true}) == std::vector<bool>{false, true, true});
    CHECK(keep_one_on({true, false}) == std::vector<bool>{true, false});
    CHECK(keep_one_on({}).empty());
}

TEST_CASE("a profile has a picture even before one is chosen") {
    Settings settings;
    CHECK(profile_icon(settings, 1) == 0);
    CHECK(profile_icon(settings, 3) == 2);
    CHECK(profile_icon(settings, kProfileIcons + 2) == 1);
    settings.set(profile_section(1), "icon", "7");
    CHECK(profile_icon(settings, 1) == 7);
}

TEST_CASE("a program belongs to one profile, whatever its case") {
    Settings settings;
    CHECK_FALSE(any_profile_apps(settings));
    add_profile_app(settings, 2, "Player.EXE");
    CHECK(any_profile_apps(settings));
    CHECK(profile_for_app(settings, "player.exe") == 2);
    add_profile_app(settings, 3, "player.exe");
    CHECK(profile_for_app(settings, "PLAYER.exe") == 3);
    CHECK(profile_apps(settings, 2).empty());
    remove_profile_app(settings, 3, "Player.exe");
    CHECK_FALSE(profile_for_app(settings, "player.exe"));
}
