#include <doctest.h>

#include "core/profiles.h"
#include "core/shortcuts.h"

using namespace monilux;

TEST_CASE("a shortcut survives a round trip through the settings") {
    Settings settings;
    CHECK(shortcuts(settings).empty());
    Shortcut wanted;
    wanted.id = add_shortcut(settings);
    wanted.key = "2,112";
    wanted.action = Shortcut::Action::down;
    wanted.monitor = "\\\\?\\DISPLAY#X";
    wanted.amount = 15;
    save_shortcut(settings, wanted);
    const auto read = shortcuts(*Settings::parse(settings.serialize()));
    REQUIRE(read.size() == 1);
    CHECK(read[0].key == wanted.key);
    CHECK(read[0].action == wanted.action);
    CHECK(read[0].monitor == wanted.monitor);
    CHECK(read[0].amount == 15);
}

TEST_CASE("a removed shortcut leaves nothing and its id is not used again") {
    Settings settings;
    const int first = add_shortcut(settings), second = add_shortcut(settings);
    remove_shortcut(settings, second);
    CHECK(settings.keys(shortcut_section(second)).empty());
    CHECK(shortcuts(settings).size() == 1);
    CHECK(add_shortcut(settings) > second);
    CHECK(shortcuts(settings)[0].id == first);
}

TEST_CASE("damaged values fall back to safe ones") {
    Settings settings;
    settings.set("shortcuts", "ids", "3,x,3,-1");
    settings.set("shortcut:3", "action", "explode");
    settings.set("shortcut:3", "amount", "900");
    const auto read = shortcuts(settings);
    REQUIRE(read.size() == 1);
    CHECK(read[0].action == Shortcut::Action::set);
    CHECK(read[0].amount == 100);
}

TEST_CASE("the owner of a key is found wherever it is, and releasing frees it") {
    Settings settings;
    Shortcut mine;
    mine.id = add_shortcut(settings);
    mine.key = "0,170";
    save_shortcut(settings, mine);
    CHECK(key_owner(settings, "0,170") == KeyOwner{shortcut_section(mine.id), "key"});
    release_key(settings, "0,170");
    CHECK(key_owner(settings, "0,170") == KeyOwner{});
    settings.set("keys", "toggle", "0,170");
    CHECK(key_owner(settings, "0,170") == KeyOwner{"keys", "toggle"});
    settings.set("keys", "toggle", "");
    settings.set(profile_section(2), "key", "0,170");
    CHECK(key_owner(settings, "0,170") == KeyOwner{profile_section(2), "key"});
    CHECK(key_owner(settings, "") == KeyOwner{});
}
