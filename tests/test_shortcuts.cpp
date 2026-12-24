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
    wanted.steps[0] = {ShortcutStep::Action::down, "\\\\?\\DISPLAY#X", 15};
    save_shortcut(settings, wanted);
    const auto read = shortcuts(*Settings::parse(settings.serialize()));
    REQUIRE(read.size() == 1);
    CHECK(read[0].key == wanted.key);
    REQUIRE(read[0].steps.size() == 1);
    CHECK(read[0].steps[0].action == ShortcutStep::Action::down);
    CHECK(read[0].steps[0].monitor == wanted.steps[0].monitor);
    CHECK(read[0].steps[0].amount == 15);
    CHECK(read[0].repeats());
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
    CHECK(read[0].steps[0].action == ShortcutStep::Action::set);
    CHECK(read[0].steps[0].amount == 100);
    settings.set("shortcut:3", "steps", "5000");
    settings.set("shortcut:3", "action2", "vcp");
    settings.set("shortcut:3", "code2", "700");
    settings.set("shortcut:3", "amount2", "-4");
    const auto more = shortcuts(settings);
    CHECK(more[0].steps.size() == kMaxSteps);
    CHECK(more[0].steps[1].code == 0xFF);
    CHECK(more[0].steps[1].amount == 0);
}

TEST_CASE("one key can hold several steps, and a removed step leaves nothing") {
    using Action = ShortcutStep::Action;
    Settings settings;
    Shortcut mine;
    mine.id = add_shortcut(settings);
    mine.cycle = true;
    mine.steps = {{Action::set, "A", 20}, {Action::vcp, "B", 60000, 0xE1}, {Action::night, "", 1}};
    save_shortcut(settings, mine);
    auto read = shortcuts(*Settings::parse(settings.serialize()));
    REQUIRE(read.size() == 1);
    REQUIRE(read[0].steps.size() == 3);
    CHECK(read[0].cycle);
    CHECK_FALSE(read[0].repeats());
    CHECK(read[0].steps[1].action == Action::vcp);
    CHECK(read[0].steps[1].monitor == "B");
    CHECK(read[0].steps[1].amount == 60000);
    CHECK(read[0].steps[1].code == 0xE1);
    CHECK(read[0].steps[2].amount == 1);
    read[0].steps.resize(1);
    save_shortcut(settings, read[0]);
    CHECK(settings.get(shortcut_section(mine.id), "action2").empty());
    CHECK(settings.get(shortcut_section(mine.id), "code2").empty());
    CHECK(shortcuts(settings)[0].steps.size() == 1);
}

TEST_CASE("only steps up and down go on while the key is held") {
    using Action = ShortcutStep::Action;
    Shortcut mine;
    mine.steps = {{Action::up, "", 5}, {Action::down, "", 5}};
    CHECK(mine.repeats());
    mine.cycle = true;
    CHECK_FALSE(mine.repeats());
    mine.cycle = false;
    mine.steps.push_back({Action::off, "", 0});
    CHECK_FALSE(mine.repeats());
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
