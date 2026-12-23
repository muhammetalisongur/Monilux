#include <doctest.h>

#include "core/vcp.h"

using namespace monilux;

TEST_CASE("capabilities: codes and input values") {
    const auto c = parse_capabilities(
        "(prot(monitor)type(lcd)model(X)cmds(01 02 03)vcp(02 10 14(05 08) 60(11 12 0F) 62 8D D6(01 04 05))mccs_ver(2.1))");
    REQUIRE(c.has_value());
    CHECK(c->supports(vcp::kBrightness));
    CHECK(c->supports(vcp::kPower));
    CHECK(c->supports(vcp::kVolume));
    CHECK_FALSE(c->supports(0x05));  // a value of 14, not a code
    CHECK_FALSE(c->supports(0x01));  // only in cmds
    CHECK(c->inputs == std::vector<std::uint8_t>{0x11, 0x12, 0x0F});
}

TEST_CASE("capabilities: upper case group, no spaces before values") {
    const auto c = parse_capabilities("VCP(1012 60(1112))");
    REQUIRE(c.has_value());
    CHECK(c->supports(0x10));
    CHECK(c->supports(0x12));
    CHECK(c->inputs.size() == 2);
}

TEST_CASE("capabilities: malformed text") {
    CHECK_FALSE(parse_capabilities("").has_value());
    CHECK_FALSE(parse_capabilities("(prot(monitor))").has_value());
    CHECK_FALSE(parse_capabilities("vcp(10 12").has_value());
}

TEST_CASE("percent scaling follows the monitor's maximum") {
    CHECK(to_percent(50, 100) == 50);
    CHECK(to_percent(128, 255) == 50);
    CHECK(to_percent(10, 0) == 0);
    CHECK(to_percent(300, 100) == 100);
    CHECK(from_percent(50, 255) == 128);
    CHECK(from_percent(150, 100) == 100);
    CHECK(from_percent(-5, 100) == 0);
}
