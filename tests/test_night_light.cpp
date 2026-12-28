#include <doctest.h>

#include <string>

#include "core/night_light.h"

using namespace monilux;
using Bytes = std::vector<std::uint8_t>;

namespace {

Bytes hex(const std::string& text) {
    Bytes bytes;
    for (std::size_t i = 0; i + 1 < text.size(); i += 3) {
        bytes.push_back(static_cast<std::uint8_t>(std::stoul(text.substr(i, 2), nullptr, 16)));
    }
    return bytes;
}

std::uint64_t varint(const Bytes& bytes, std::size_t at) {
    std::uint64_t value = 0;
    for (int shift = 0;; shift += 7, ++at) {
        value |= static_cast<std::uint64_t>(bytes[at] & 0x7F) << shift;
        if (!(bytes[at] & 0x80)) return value;
    }
}

// Written by Windows 11 (build 26100): before the switch was ever used, then after
// "Turn on now", then after "Turn off now".
const Bytes kUntouched = hex("43 42 01 00 0A 02 01 00 2A 06 EE BE AE D9 06 2A 2B 0E 10 43 42 01 00 C6 14 DF B4 E3 9E EA D8 E4 EE 01 00 00 00 00");
const Bytes kOnByWindows = hex("43 42 01 00 0A 02 01 00 2A 06 8C 93 AF D9 06 2A 2B 0E 15 43 42 01 00 10 00 D0 0A 02 C6 14 F7 AD 8A F4 FB DB E4 EE 01 00 00 00 00");
const Bytes kOffByWindows = hex("43 42 01 00 0A 02 01 00 2A 06 91 93 AF D9 06 2A 2B 0E 13 43 42 01 00 D0 0A 02 C6 14 B8 BF A3 8F FC DB E4 EE 01 00 00 00 00");

}  // namespace

TEST_CASE("the state Windows wrote is read") {
    CHECK(night_light_on(kUntouched) == false);
    CHECK(night_light_on(kOnByWindows) == true);
    CHECK(night_light_on(kOffByWindows) == false);
}

TEST_CASE("switching gives byte for byte what Windows writes") {
    CHECK(with_night_light(kUntouched, true, varint(kOnByWindows, 10), varint(kOnByWindows, 30)) == kOnByWindows);
    CHECK(with_night_light(kOnByWindows, false, varint(kOffByWindows, 10), varint(kOffByWindows, 28)) == kOffByWindows);
}

TEST_CASE("switched twice within a second, the later state still counts as newer") {
    const auto at = varint(kOnByWindows, 10);
    const auto off = with_night_light(kOnByWindows, false, at, 1);
    REQUIRE(off);
    CHECK(varint(*off, 10) == at + 1);
    const auto on = with_night_light(*off, true, at, 2);
    REQUIRE(on);
    CHECK(varint(*on, 10) == at + 2);
    CHECK(night_light_on(*on) == true);
}

TEST_CASE("an unknown or damaged blob is left alone") {
    CHECK_FALSE(night_light_on(Bytes{}));
    CHECK_FALSE(with_night_light(Bytes{1, 2, 3}, true, 1, 1));
    Bytes other = kOnByWindows;
    other[4] = 0x0B;
    CHECK_FALSE(night_light_on(other));
    other = kOnByWindows;
    other[18] = 0x16;  // wrong length
    CHECK_FALSE(night_light_on(other));
    other = kOnByWindows;
    other[25] = 0xD1;  // a field that is not expected
    CHECK_FALSE(with_night_light(other, false, 1, 1));
    CHECK_FALSE(night_light_on(Bytes(kOnByWindows.begin(), kOnByWindows.end() - 1)));
}

namespace {
// Written by Windows 11 (build 26100): the strength never chosen, then its slider at 0, 25, 60 and 100.
const Bytes kUsual = hex("43 42 01 00 0A 02 01 00 2A 06 EA 88 A3 D9 06 2A 2B 0E 17 43 42 01 00 02 01 CA 14 0E 15 00 CA 1E 0E 07 00 CA 32 00 CA 3C 00 00 00 00 00");
const std::pair<int, Bytes> kStrengths[] = {
    {0, hex("43 42 01 00 0A 02 01 00 2A 06 A3 C7 BF D9 06 2A 2B 0E 1B 43 42 01 00 02 01 CA 14 0E 15 00 CA 1E 0E 07 00 CF 28 C8 65 CA 32 00 CA 3C 00 00 00 00 00")},
    {25, hex("43 42 01 00 0A 02 01 00 2A 06 A6 C7 BF D9 06 2A 2B 0E 1B 43 42 01 00 02 01 CA 14 0E 15 00 CA 1E 0E 07 00 CF 28 EE 50 CA 32 00 CA 3C 00 00 00 00 00")},
    {60, hex("43 42 01 00 0A 02 01 00 2A 06 A9 C7 BF D9 06 2A 2B 0E 1B 43 42 01 00 02 01 CA 14 0E 15 00 CA 1E 0E 07 00 CF 28 F0 33 CA 32 00 CA 3C 00 00 00 00 00")},
    {100, hex("43 42 01 00 0A 02 01 00 2A 06 AC C7 BF D9 06 2A 2B 0E 1B 43 42 01 00 02 01 CA 14 0E 15 00 CA 1E 0E 07 00 CF 28 E0 12 CA 32 00 CA 3C 00 00 00 00 00")},
};
}

TEST_CASE("the strength is read and written byte for byte as Windows does") {
    CHECK(night_strength(kUsual) == 48);
    for (const auto& [percent, blob] : kStrengths) {
        CAPTURE(percent);
        CHECK(night_strength(blob) == percent);
        CHECK(with_night_strength(kUsual, percent, varint(blob, 10)) == blob);
        if (percent) CHECK(with_night_strength(kStrengths[0].second, percent, varint(blob, 10)) == blob);
    }
    for (int percent = 0; percent <= 100; ++percent) CHECK(night_strength(*with_night_strength(kUsual, percent, 1)) == percent);
}

TEST_CASE("own hours and sun times are kept, unknown settings left alone") {
    const Bytes hours = hex("43 42 01 00 0A 02 01 00 2A 06 01 2A 2B 0E 24 43 42 01 00 02 01 C2 0A 00 CA 14 0E 15 00 CA 1E 0E 07 2E 1E 00 CA 32 0E 10 2E 31 00 CA 3C 0E 08 2E 2F 00 00 00 00 00");
    REQUIRE(night_strength(hours) == 48);
    const auto changed = with_night_strength(hours, 70, 1);
    REQUIRE(changed);
    CHECK(changed->size() == hours.size() + 4);
    CHECK(night_strength(*changed) == 70);
    CHECK(Bytes(changed->end() - 18, changed->end()) == Bytes(hours.end() - 18, hours.end()));
    Bytes other = kUsual;
    other[29] = 0xCB;
    CHECK_FALSE(with_night_strength(other, 50, 1));
    CHECK_FALSE(night_strength(Bytes(kUsual.begin(), kUsual.end() - 1)));
    CHECK_FALSE(night_strength(kOnByWindows));
    CHECK_FALSE(night_strength(Bytes{}));
}
