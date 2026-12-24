#include <doctest.h>

#include "core/key_binding.h"

using namespace monilux;

TEST_CASE("bindings survive a round trip") {
    const KeyBinding binding{kControl | kAlt, 0x26};
    CHECK(parse_binding(to_string(binding)) == binding);
    CHECK(parse_binding("0,170") == KeyBinding{0, 170});
    CHECK(parse_binding(to_string({kWin, kHidKey | 0xCF})) == KeyBinding{kWin, kHidKey | 0xCF});
}

TEST_CASE("mouse buttons and keys without a key code are bindings, the main buttons are not") {
    for (const unsigned key : {4u, 5u, 6u, kTiltKey | 1u, kTiltKey | 2u}) CHECK(key_kind(key) == KeyKind::mouse);
    CHECK(parse_binding(to_string({0, kScanKey | 0x163})) == KeyBinding{0, kScanKey | 0x163});
    CHECK(parse_binding(to_string({kAlt, kDeviceKey | 0x1234abcu})) == KeyBinding{kAlt, kDeviceKey | 0x1234abcu});
    for (const unsigned key : {0u, 1u, 2u, 255u, kTiltKey | 3u, kScanKey}) CHECK(key_kind(key) == KeyKind::invalid);
}

TEST_CASE("empty, malformed and out of range text is no binding") {
    for (const char* text : {"", "170", "a,b", "0,0", "0,300", "16,65", "1,65x"}) {
        CAPTURE(text);
        CHECK_FALSE(parse_binding(text).has_value());
    }
}

TEST_CASE("Win+L is reserved") {
    CHECK(is_reserved({kWin, 'L'}));
    CHECK_FALSE(is_reserved({kControl, 'L'}));
}
