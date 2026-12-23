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
