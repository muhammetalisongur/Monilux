#include <doctest.h>

#include "core/transfer.h"

using namespace monilux;

namespace {
const std::string kOldA = R"(\\?\DISPLAY#AAA0001#5&1&0&UID1#{g})", kOldB = R"(\\?\DISPLAY#AAA0001#5&1&0&UID2#{g})";
const std::string kNewA = R"(\\?\DISPLAY#AAA0001#7&9&0&UID8#{g})", kNewB = R"(\\?\DISPLAY#AAA0001#7&9&0&UID9#{g})";
const std::string kOther = R"(\\?\DISPLAY#BBB0002#7&9&0&UID3#{g})";
}

TEST_CASE("what is exported comes back, without what only counted here") {
    Settings settings;
    settings.set("general", "language", "tr");
    settings.set("schedule", "applied", "123");
    const auto back = import_settings(export_settings(settings));
    REQUIRE(back);
    CHECK(back->get("general", "language") == "tr");
    CHECK(back->get("schedule", "applied") == "0");
}

TEST_CASE("other files are not taken for settings") {
    CHECK_FALSE(import_settings("hello"));
    CHECK_FALSE(import_settings(""));
    CHECK_FALSE(import_settings("[fonts]\na=b\n"));
}

TEST_CASE("monitors of the same model take over, everywhere they are named") {
    Settings settings;
    settings.set("monitor:" + kOldA, "name", "Left");
    settings.set("monitor:" + kOldB, "name", "Right");
    settings.set("profile:1", "level:" + kOldA, "30");
    settings.set("shortcut:1", "monitor", kOldB);
    adapt_monitors(settings, {kNewA, kNewB, kOther});
    CHECK(settings.get("monitor:" + kNewA, "name") == "Left");
    CHECK(settings.get("monitor:" + kNewB, "name") == "Right");
    CHECK(settings.get("profile:1", "level:" + kNewA) == "30");
    CHECK(settings.get("shortcut:1", "monitor") == kNewB);
    CHECK(settings.keys("monitor:" + kOther).empty());
}

TEST_CASE("connected monitors keep their own, and unknown models stay") {
    Settings settings;
    settings.set("monitor:" + kOldA, "name", "Left");
    settings.set("monitor:" + kOther, "name", "Other");
    adapt_monitors(settings, {kOldA, kNewB});
    CHECK(settings.get("monitor:" + kOldA, "name") == "Left");
    CHECK(settings.get("monitor:" + kOther, "name") == "Other");
    CHECK(settings.keys("monitor:" + kNewB).empty());
}

TEST_CASE("the warning about monitor codes is not answered by a file") {
    Settings imported, now;
    imported.set("vcp", "accepted", "1");
    keep_own_choices(imported, now);
    CHECK(imported.get_int("vcp", "accepted", 0) == 0);
}

TEST_CASE("a file that changes nothing is told from one that does") {
    Settings now;
    now.set("general", "language", "tr");
    now.set("update", "day", "20000");
    now.set("monitor:" + kOldA, "powers", "1,4,5");
    Settings file = *import_settings(export_settings(now));
    CHECK_FALSE(settings_differ(now, file));
    file.set("monitor:" + kOldA, "powers", "");
    file.set("theme", "applied", "dark");
    CHECK_FALSE(settings_differ(now, file));
    file.set("general", "language", "");
    CHECK(settings_differ(now, file));
    file.set("general", "language", "tr");
    file.set("entry:1", "level", "40");  // only in the file
    CHECK(settings_differ(now, file));
}

TEST_CASE("a backup that is used again keeps what was found out meanwhile") {
    Settings now, backup;
    now.set("update", "day", "20001");
    now.set("update", "told", "1.1.0");
    backup.set("update", "day", "20000");
    backup.set("general", "language", "tr");
    backup.set("theme", "applied", "dark");
    revive_backup(backup, now);
    CHECK(backup.get("update", "day") == "20001");
    CHECK(backup.get("update", "told") == "1.1.0");
    CHECK(backup.get("general", "language") == "tr");
    CHECK(backup.get("theme", "applied").empty());
}
