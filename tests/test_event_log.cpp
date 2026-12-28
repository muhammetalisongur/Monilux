#include <doctest.h>

#include "core/event_log.h"

using namespace monilux;

namespace {
const std::string kId = R"(\\?\DISPLAY#AAA0001#5&1&0&UID7#{e6f0-aa})";
}

TEST_CASE("nothing is kept while the log is off, and turning it off forgets") {
    EventLog log;
    log.add("t", "early");
    CHECK(log.text().empty());
    log.record(true);
    log.add("t", "one");
    CHECK(log.text() == "t  one\n");
    log.record(true);
    CHECK(log.text() == "t  one\n");
    log.record(false);
    CHECK(log.text().empty());
}

TEST_CASE("only the newest lines stay") {
    EventLog log;
    log.record(true);
    for (std::size_t i = 0; i <= EventLog::kMostLines; ++i) log.add("t", std::to_string(i) + ";");
    CHECK(log.text().starts_with("t  1;\n"));
    CHECK(log.text().ends_with("t  1000;\n"));
}

TEST_CASE("monitor ids are shortened wherever they stand") {
    CHECK(short_monitor_ids("set " + kId + " to 5, " + kId) == "set AAA0001/UID7 to 5, AAA0001/UID7");
    CHECK(short_monitor_ids("nothing here") == "nothing here");
    CHECK(short_monitor_ids(R"(\\?\DISPLAY#broken)") == "monitor");
    CHECK(short_monitor_ids("").empty());
}

TEST_CASE("the settings to share say nothing personal") {
    Settings settings;
    settings.set("sun", "latitude", "12.5");
    settings.set("sun", "place", "Hometown");
    settings.set("wallpaper", "dark", R"(D:\Pictures\me.jpg)");
    settings.set("wallpaper", "mode", "own");
    settings.set("wallpaper", "before", R"(pictures||D:\Pictures\me.jpg)");
    settings.set("profile:1", "apps", "secretgame.exe");
    settings.set("profile:1", "name", "Private");
    settings.set("profile:1", "level:" + kId, "30");
    settings.set("monitor:" + kId, "input:49", "Work laptop");
    settings.set("shortcut:1", "monitor", kId);
    settings.set("later", "folder", R"(C:\somewhere)");
    const std::string text = shareable_settings(settings);
    for (const char* secret : {"12.5", "Hometown", "Pictures", "secretgame", "Private", "Work laptop", "somewhere", "DISPLAY"}) {
        CAPTURE(secret);
        CHECK(text.find(secret) == std::string::npos);
    }
    CHECK(text.find("mode=own") != std::string::npos);
    CHECK(text.find("level:AAA0001/UID7=30") != std::string::npos);
    CHECK(text.find("monitor=AAA0001/UID7") != std::string::npos);
    CHECK(text.find("[monitor:AAA0001/UID7]") != std::string::npos);
}
