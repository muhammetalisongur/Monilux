#include <doctest.h>

#include "core/games.h"

using namespace monilux;

TEST_CASE("games are told by where they are installed") {
    CHECK(game_path(L"D:\\SteamLibrary\\SteamApps\\common\\Some Game\\game.exe", {}));
    CHECK(game_path(L"C:\\XboxGames\\Some Game\\Content\\game.exe", {}));
    CHECK(game_path(L"C:\\Program Files\\Epic Games\\Some Game\\game.exe", {}));
    CHECK_FALSE(game_path(L"C:\\Program Files (x86)\\Epic Games\\Launcher\\Portal\\launcher.exe", {}));
    CHECK_FALSE(game_path(L"C:\\Program Files (x86)\\Steam\\steam.exe", {}));
    CHECK_FALSE(game_path(L"C:\\Program Files\\Browser\\browser.exe", {}));
    CHECK_FALSE(game_path(L"", {L""}));
}

TEST_CASE("games that Windows has recorded count wherever they are") {
    const std::vector<std::wstring> recorded{L"D:\\Old\\Game.exe"};
    CHECK(game_path(L"d:\\old\\game.EXE", recorded));
    CHECK_FALSE(game_path(L"d:\\old\\setup.exe", recorded));
}
