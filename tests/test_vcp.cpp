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
    CHECK(c->powers == std::vector<std::uint8_t>{0x01, 0x04, 0x05});
    CHECK(restores_factory(0x04));
    CHECK_FALSE(restores_factory(vcp::kPower));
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

TEST_CASE("a monitor is only switched off in a way it says it has") {
    const auto support = [](const char* text) { return power_support(*parse_capabilities(text)); };
    CHECK(support("vcp(10 12)") == "none");
    CHECK(support("vcp(10 D6)") == "any");
    CHECK(support("vcp(10 D6(01 04 05))") == "1,4,5");
    CHECK(can_switch_off(""));  // not asked yet
    CHECK(can_switch_off("any"));
    CHECK_FALSE(can_switch_off("none"));
    CHECK_FALSE(can_switch_off("1"));
    CHECK(can_full_off("1,4,5"));
    CHECK(can_full_off("any"));
    CHECK_FALSE(can_full_off("1,4"));
    CHECK_FALSE(can_full_off(""));
    CHECK_FALSE(can_full_off("1,15"));
    CHECK(power_off_value("1,4,5", false) == 4);
    CHECK(power_off_value("1,4,5", true) == 5);
    CHECK(power_off_value("1,4", true) == 4);
    CHECK(power_off_value("1,5", false) == 5);
    CHECK(power_off_value("1,2,3", true) == 3);
    CHECK(power_off_value("", true) == 4);
}

TEST_CASE("the mildest reset a monitor offers is used") {
    const auto code = [](const char* text) { return factory_reset_code(*parse_capabilities(text)); };
    CHECK(code("vcp(02 04 05 08 10 12)") == kResetLevels);
    CHECK(code("vcp(02 04 08 10 12)") == kResetAll);
    CHECK_FALSE(code("vcp(02 08 10 12 14(04 05))").has_value());
}

TEST_CASE("an unlisted code counts only when its answer is its own") {
    const VcpAnswer bright{100, 100}, version{514, 65535}, volume{50, 100};
    CHECK(really_supports(vcp::kVolume, bright, volume, version, volume));
    CHECK_FALSE(really_supports(vcp::kVolume, bright, bright, version, version));  // an echo
    CHECK(really_supports(vcp::kVolume, bright, bright, version, bright));         // as loud as it is bright
    CHECK_FALSE(really_supports(vcp::kVolume, bright, volume, bright, volume));    // cannot be told
    CHECK_FALSE(really_supports(vcp::kVolume, bright, {0, 0}, version, {0, 0}));
    CHECK_FALSE(really_supports(vcp::kMute, bright, volume, version, volume));
    CHECK(really_supports(vcp::kMute, bright, {2, 2}, version, {2, 2}));
    CHECK(really_supports(vcp::kPower, bright, {1, 5}, version, {1, 5}));
    CHECK_FALSE(really_supports(vcp::kPower, bright, {0, 5}, version, {0, 5}));
}
