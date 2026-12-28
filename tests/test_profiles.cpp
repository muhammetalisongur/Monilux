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

TEST_CASE("a new profile is named after the smallest free number") {
    Settings settings;
    CHECK(profile_number(settings, add_profile(settings)) == 4);
    for (const int id : {1, 2, 3, 4}) remove_profile(settings, id);
    const int first = add_profile(settings), second = add_profile(settings);
    CHECK(first == 5);
    CHECK(profile_number(settings, first) == 1);
    CHECK(profile_number(settings, second) == 2);
    CHECK_FALSE(profile_has_content(settings, first));
    remove_profile(settings, first);
    CHECK(profile_number(settings, second) == 2);  // it keeps its name
    CHECK(profile_number(settings, add_profile(settings)) == 1);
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

TEST_CASE("a removed profile leaves nothing behind") {
    Settings settings;
    ProfileMonitor wanted;
    wanted.level = 40;
    set_profile_monitor(settings, 2, "a", wanted);
    settings.set(profile_section(2), "key", "2,112");
    remove_profile(settings, 2);
    CHECK(settings.keys(profile_section(2)).empty());
}

TEST_CASE("a profile with nothing left in it is not offered") {
    Settings settings;
    ProfileMonitor wanted;
    wanted.off = true;
    set_profile_monitor(settings, 1, "a", wanted);
    CHECK(profile_has_content(settings, 1));
    set_profile_monitor(settings, 1, "a", ProfileMonitor{});
    CHECK_FALSE(profile_has_content(settings, 1));
    settings.set(profile_section(1), "theme", "dark");
    CHECK(profile_has_content(settings, 1));
}

TEST_CASE("only what a temporary profile changes comes back") {
    ProfileMonitor now;
    now.level = 60;
    now.contrast = 75;
    now.volume = 30;
    now.input = 17;
    ProfileMonitor wanted;
    wanted.level = 20;
    const ProfileMonitor back = values_to_return(wanted, now);
    CHECK(back.level == 60);
    CHECK_FALSE(back.contrast);
    CHECK_FALSE(back.volume);
    CHECK_FALSE(back.input);
    ProfileMonitor off;
    off.off = true;
    CHECK_FALSE(values_to_return(off, now).touches());
    CHECK_FALSE(values_to_return(ProfileMonitor{}, now).touches());
}

TEST_CASE("a second temporary profile keeps the first state") {
    ProfileMonitor kept, later;
    kept.level = 60;
    later.level = 20;
    later.contrast = 75;
    keep_first(kept, later);
    CHECK(kept.level == 60);
    CHECK(kept.contrast == 75);
}

TEST_CASE("monitors are switched off and back on as profiles change") {
    const std::vector<std::wstring> all{L"a", L"b", L"c"};
    PowerPlan plan = power_plan(all, {L"b"}, {});
    CHECK(plan.sleep == std::vector<std::wstring>{L"b"});
    CHECK(plan.wake.empty());
    CHECK(plan.off_after == std::vector<std::wstring>{L"b"});
    plan = power_plan(all, {L"c"}, {L"b"});
    CHECK(plan.wake == std::vector<std::wstring>{L"b"});
    CHECK(plan.sleep == std::vector<std::wstring>{L"c"});
    // A monitor Windows stopped listing while off is still remembered, and woken later.
    plan = power_plan({L"a"}, {L"b"}, {L"b"});
    CHECK(plan.sleep.empty());
    CHECK(plan.off_after == std::vector<std::wstring>{L"b"});
    plan = power_plan({L"a"}, {}, {L"b"});
    CHECK(plan.wake == std::vector<std::wstring>{L"b"});
    CHECK(plan.off_after.empty());
}

TEST_CASE("the taskbar, Start and the task switcher do not end a program's turn") {
    CHECK(passing_window(L"Shell_TrayWnd", L"explorer.exe"));
    CHECK(passing_window(L"TopLevelWindowForOverflowXamlIsland", L"explorer.exe"));
    CHECK(passing_window(L"XamlExplorerHostIslandWindow", L"explorer.exe"));
    CHECK(passing_window(L"Windows.UI.Core.CoreWindow", L"searchhost.exe"));
    CHECK_FALSE(passing_window(L"CabinetWClass", L"explorer.exe"));
    CHECK_FALSE(passing_window(L"Progman", L"explorer.exe"));
    CHECK_FALSE(passing_window(L"Notepad", L"notepad.exe"));
}

TEST_CASE("a key is taken from whatever had it before") {
    Settings settings;
    settings.set("keys", "up", "2,112");
    settings.set("keys", "down", "2,113");
    settings.set(profile_section(2), "key", "2,112");
    release_key(settings, "2,112");
    CHECK(settings.get("keys", "up").empty());
    CHECK(settings.get(profile_section(2), "key").empty());
    CHECK(settings.get("keys", "down") == "2,113");
    release_key(settings, "");
    CHECK(settings.get("keys", "down") == "2,113");
}

TEST_CASE("extra dimming is kept with a level of 0 % and given back with it") {
    Settings settings;
    ProfileMonitor wanted;
    wanted.level = 0;
    wanted.shade = 40;
    set_profile_monitor(settings, 1, "a", wanted);
    CHECK(profile_monitor(settings, 1, "a").shade == 40);
    ProfileMonitor now;
    now.level = 0;
    now.shade = 15;
    ProfileMonitor kept = values_to_return(wanted, now);
    CHECK(kept.shade == 15);
    keep_first(kept, wanted);
    CHECK(kept.shade == 15);
    wanted.level = 20;
    set_profile_monitor(settings, 1, "a", wanted);
    CHECK_FALSE(profile_monitor(settings, 1, "a").shade);
}

TEST_CASE("only the program's screen: a choice that needs a program") {
    Settings settings;
    settings.set(profile_section(1), "here_only", "1");
    CHECK_FALSE(profile_here_only(settings, 1));
    add_profile_app(settings, 1, "film.exe");
    CHECK(profile_here_only(settings, 1));
    CHECK(any_profile_here_only(settings));
}

TEST_CASE("chosen monitors bring their profile once all of them are attached") {
    Settings settings;
    const int one = add_profile(settings), two = add_profile(settings);
    set_profile_set(settings, one, {"b"});
    CHECK(profile_for_change(settings, {"a"}, {"a", "b"}) == one);
    CHECK_FALSE(profile_for_change(settings, {"a", "b"}, {"a", "b", "c"}));  // it was there already
    CHECK_FALSE(profile_for_change(settings, {"a", "b"}, {"a"}));
    CHECK(profile_for_change(settings, {"a", "b"}, {"b"}) == one);           // these and no others
    set_profile_set(settings, two, {"b", "c"});
    CHECK(profile_for_change(settings, {"a"}, {"a", "b", "c"}) == two);      // the larger set
    CHECK(profile_for_change(settings, {"a", "b"}, {"a", "b", "c"}) == two);
    CHECK_FALSE(profile_for_change(settings, {"a"}, {}));
}

TEST_CASE("a set of monitors has one profile") {
    Settings settings;
    const int home = add_profile(settings), work = add_profile(settings);
    CHECK_FALSE(any_profile_set(settings));
    CHECK_FALSE(profile_for_set(settings, {}));
    set_profile_set(settings, home, {"b", "a", "b"});
    CHECK(profile_set(settings, home) == std::vector<std::string>{"a", "b"});
    CHECK(profile_for_set(settings, {"b", "a"}) == home);  // the order does not matter
    CHECK_FALSE(profile_for_set(settings, {"a"}));         // a part of it is another set
    CHECK_FALSE(profile_for_set(settings, {"a", "b", "c"}));
    set_profile_set(settings, work, {"a", "b"});
    CHECK(profile_for_set(settings, {"a", "b"}) == work);
    CHECK(profile_set(settings, home).empty());
    set_profile_set(settings, home, {"a"});
    set_profile_set(settings, work, {});
    CHECK(any_profile_set(settings));
    remove_profile(settings, home);
    CHECK_FALSE(any_profile_set(settings));
    set_attached_set(settings, {"b", "a"});
    CHECK(attached_set(settings) == monitor_set({"a", "b"}));
}
