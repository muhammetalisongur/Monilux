#include <doctest.h>

#include "core/awake.h"
#include "core/event_log.h"
#include "core/known_programs.h"
#include "core/profiles.h"
#include "core/transfer.h"

using namespace monilux;

TEST_CASE("a chosen program is remembered for as long as something asks for it") {
    Settings settings;
    add_awake_app(settings, "Code.exe");
    remember_program(settings, "Code.exe", {"Visual Studio Code", "C:\\Apps\\Code.exe"});
    remember_program(settings, "gone.exe", {"Gone", ""});
    tidy_programs(settings);
    CHECK(known_program(settings, "code.EXE").name == "Visual Studio Code");
    CHECK(known_program(settings, "gone.exe").name.empty());

    add_profile_app(settings, 1, "code.exe");
    remove_awake_app(settings, "code.exe");
    tidy_programs(settings);
    CHECK(known_program(settings, "code.exe").path == "C:\\Apps\\Code.exe");
    remove_profile_app(settings, 1, "code.exe");
    tidy_programs(settings);
    CHECK(known_program(settings, "code.exe").name.empty());
}

TEST_CASE("where a program is stays on this computer") {
    Settings settings;
    add_awake_app(settings, "code.exe");
    remember_program(settings, "code.exe", {"Visual Studio Code", "C:\\Users\\someone\\Code.exe"});
    const std::string file = export_settings(settings);
    CHECK(file.find("Visual Studio Code") != std::string::npos);
    CHECK(file.find("someone") == std::string::npos);
    CHECK_FALSE(settings_differ(settings, *import_settings(file)));
    const std::string shared = shareable_settings(settings);
    CHECK(shared.find("Visual Studio Code") == std::string::npos);
    CHECK(shared.find("program:") == std::string::npos);
}

TEST_CASE("a program without a name goes by its file") {
    CHECK(plain_program_name("Tool.EXE") == "Tool");
    CHECK(plain_program_name("tool") == "tool");
}

TEST_CASE("a saved file keeps the mode of the screen, but not a time that runs") {
    Settings settings;
    add_awake_app(settings, "film.exe");
    set_awake(settings, AwakeMode::off, 1000);
    CHECK(awake_state(*import_settings("[general]\n" + export_settings(settings) + "[keys]\nstep=5\n"), 1000).mode == AwakeMode::off);
    set_awake(settings, AwakeMode::automatic, 1000);
    set_awake(settings, AwakeMode::timed, 1000);
    const auto saved = import_settings(export_settings(settings) + "[keys]\nstep=5\n");
    REQUIRE(saved);
    CHECK(awake_state(*saved, 1000).mode == AwakeMode::automatic);
    CHECK(saved->get("awake", "until").empty());
}
