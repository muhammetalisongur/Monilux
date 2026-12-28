#include <doctest.h>

#include "core/awake.h"

using namespace monilux;

TEST_CASE("the screen is kept on for a while, for good or not at all") {
    Settings settings;
    CHECK(awake_state(settings, 1000).mode == AwakeMode::off);
    set_awake(settings, AwakeMode::always, 1000);
    CHECK(awake_state(settings, 9'000'000).mode == AwakeMode::always);
    settings.set("awake", "minutes", "30");
    set_awake(settings, AwakeMode::timed, 1000);
    CHECK(awake_state(settings, 1000).until == 1000 + 1800);
    CHECK(awake_state(settings, 2799).mode == AwakeMode::timed);
    CHECK(awake_state(settings, 2800).mode == AwakeMode::off);
    set_awake(settings, AwakeMode::off, 1000);
    CHECK(awake_state(settings, 1000).mode == AwakeMode::off);
}

TEST_CASE("a damaged or far away end counts as over") {
    Settings settings;
    settings.set("awake", "mode", "timed");
    CHECK(awake_state(settings, 1000).mode == AwakeMode::off);
    settings.set("awake", "until", "soon");
    CHECK(awake_state(settings, 1000).mode == AwakeMode::off);
    settings.set("awake", "until", "99999999999");
    CHECK(awake_state(settings, 1000).mode == AwakeMode::off);
    settings.set("awake", "minutes", "0");
    CHECK(awake_minutes(settings) == 1);
}

TEST_CASE("the automatic mode goes on after a time chosen in between") {
    Settings settings;
    set_awake(settings, AwakeMode::automatic, 1000);
    CHECK(awake_state(settings, 9'000'000).mode == AwakeMode::automatic);
    settings.set("awake", "minutes", "30");
    set_awake(settings, AwakeMode::timed, 1000);
    set_awake(settings, AwakeMode::timed, 1500);
    CHECK(awake_state(settings, 1500).mode == AwakeMode::timed);
    CHECK(awake_state(settings, 9000).mode == AwakeMode::automatic);
    set_awake(settings, AwakeMode::always, 9000);
    set_awake(settings, AwakeMode::timed, 9000);
    CHECK(awake_state(settings, 99'000).mode == AwakeMode::off);
}

TEST_CASE("what an earlier version was told about programs and the full screen still holds") {
    Settings settings;
    add_awake_app(settings, "film.exe");
    CHECK(awake_state(settings, 1000).mode == AwakeMode::automatic);
    settings.set("awake", "mode", "timed");
    CHECK(awake_state(settings, 1000).mode == AwakeMode::automatic);
    set_awake(settings, AwakeMode::off, 1000);
    CHECK(awake_state(settings, 1000).mode == AwakeMode::off);
    Settings full;
    full.set("awake", "fullscreen", "1");
    CHECK(awake_state(full, 1000).mode == AwakeMode::automatic);
}

TEST_CASE("the moment shortly before Windows turns the screen off") {
    CHECK(before_screen_off(180, 0) == 170'000);
    CHECK(before_screen_off(180, 100'000) == 70'000);
    CHECK(before_screen_off(180, 170'000) == 0);
    CHECK(before_screen_off(180, 900'000) == 0);
    CHECK(before_screen_off(10, 0) == 5'000);
}

TEST_CASE("screens turn off later than they are dimmed") {
    Settings settings;
    CHECK(idle_off_minutes(settings) == 15);
    settings.set("idle", "minutes", "20");
    CHECK(idle_off_minutes(settings) == 21);
    settings.set("idle", "off_minutes", "45");
    CHECK(idle_off_minutes(settings) == 45);
}

TEST_CASE("programs keep the screen on by name, whatever its case") {
    Settings settings;
    CHECK(awake_apps(settings).empty());
    add_awake_app(settings, "Slides.EXE");
    add_awake_app(settings, "slides.exe");
    add_awake_app(settings, "film.exe");
    add_awake_app(settings, "");
    add_awake_app(settings, "a|b.exe");
    CHECK(awake_apps(settings) == std::vector<std::string>{"slides.exe", "film.exe"});
    CHECK(keeps_awake(settings, "SLIDES.exe"));
    remove_awake_app(settings, "Slides.exe");
    CHECK_FALSE(keeps_awake(settings, "slides.exe"));
    CHECK(keeps_awake(settings, "film.exe"));
}
