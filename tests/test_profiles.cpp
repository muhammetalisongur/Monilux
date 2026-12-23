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
