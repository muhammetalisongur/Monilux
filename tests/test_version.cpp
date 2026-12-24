#include <doctest.h>

#include "core/version.h"

using namespace monilux;

TEST_CASE("the version of a release is read from its description") {
    CHECK(release_version(R"({"url":"x","tag_name": "v1.4.0","name":"y"})") == "1.4.0");
    CHECK(release_version(R"({"tag_name":"2"})") == "2");
    CHECK_FALSE(release_version(R"({"message":"Not Found"})"));
    CHECK_FALSE(release_version(R"({"tag_name":"nightly"})"));
    CHECK_FALSE(release_version(R"({"tag_name":)"));
}

TEST_CASE("only a higher number is newer") {
    CHECK(newer_version("0.2.0", "0.1.9"));
    CHECK(newer_version("1.0", "0.9.9"));
    CHECK(newer_version("0.1.10", "0.1.9"));
    CHECK_FALSE(newer_version("0.1.0", "0.1.0"));
    CHECK_FALSE(newer_version("0.1", "0.1.0"));
    CHECK_FALSE(newer_version("0.0.9", "0.1.0"));
    CHECK_FALSE(newer_version("x", "0.1.0"));
}
