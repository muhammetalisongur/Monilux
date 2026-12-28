#include <doctest.h>

#include "core/transfer.h"
#include "core/warmth.h"

using namespace monilux;

TEST_CASE("the colours of a monitor survive the settings file") {
    const Gains own{1, 100, 98, 255};
    CHECK(parse_gains(gains_text(own)) == own);
    for (const char* text : {"", "1", "1,2,3", "1,2,3,", "1,2,3,4,5", "1,2,x,4", "1, 2,3,4", "-1,2,3,4", "1,2,3,70000"}) CHECK_FALSE(parse_gains(text));
}

TEST_CASE("warmer takes away blue first, then green, and never red") {
    const Gains own{5, 100, 100, 100};
    CHECK(warm_gains(own, 0) == own);
    Gains before = own;
    for (int percent = 10; percent <= 100; percent += 10) {
        const Gains warm = warm_gains(own, percent);
        CHECK(warm.red == 100);
        CHECK(warm.green < before.green);
        CHECK(warm.blue <= before.blue);
        CHECK(warm.blue < warm.green);
        before = warm;
    }
    CHECK(before.green > 30);  // the picture stays readable
    CHECK(before.blue > 0);    // and what is read back is a value
    const Gains usual = warm_gains(own, 48);  // 3956 K, as in Windows
    CHECK(usual.green == 81);
    CHECK(usual.blue == 66);
    CHECK(warm_gains(own, 400) == warm_gains(own, 100));
}

TEST_CASE("the user's own balance is kept in proportion") {
    const Gains own{11, 90, 50, 80};
    const Gains warm = warm_gains(own, 50), even = warm_gains({11, 100, 100, 100}, 50);
    CHECK(warm.red == 90);
    CHECK(warm.green * 2 >= even.green - 1);
    CHECK(warm.green * 2 <= even.green + 1);
}

TEST_CASE("colours are put back only where they are still ours") {
    const Gains own{1, 100, 100, 100};
    Gains now = warm_gains(own, 48);
    now.preset = 11;
    CHECK(still_warm(now, own, 48));
    CHECK_FALSE(still_warm(own, own, 48));
    CHECK_FALSE(still_warm({11, 90, 85, 70}, own, 48));  // set by hand meanwhile
    CHECK_FALSE(still_warm(own, own, 0));
}

TEST_CASE("another computer does not get the colours of this one") {
    Settings settings;
    settings.set("monitor:x", "gains", "1,100,100,100");
    settings.set("monitor:x", "name", "Left");
    settings.set("night", "warm", "1");
    settings.set("general", "language", "tr");
    const auto back = import_settings(export_settings(settings));
    REQUIRE(back);
    CHECK(back->get("monitor:x", "gains").empty());
    CHECK(back->get("monitor:x", "name") == "Left");
    CHECK(back->get("night", "warm").empty());
}
