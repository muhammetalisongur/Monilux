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

TEST_CASE("Shift with the numeric pad while Num Lock is on") {
    constexpr unsigned kLeftShift = 0xA0, kPageUp = 0x21, kPad9 = 0x69;
    PadShift pad;
    CHECK_FALSE(pad.hides(kLeftShift, 0x2A));  // a real one
    CHECK(pad.real({kControl | kShift, kPageUp}, false) == KeyBinding{kControl | kShift, kPageUp});
    CHECK(pad.hides(kLeftShift, 0x22A));       // taken away before the key
    CHECK(pad.real({kControl, kPageUp}, false) == KeyBinding{kControl | kShift, kPad9});
    CHECK(pad.real({kControl, kPageUp}, true) == KeyBinding{kControl, kPageUp});  // Page Up of its own
    CHECK(pad.real({kControl, 'A'}, false) == KeyBinding{kControl, 'A'});
    CHECK(pad.hides(kLeftShift, 0x22A));       // given back
    CHECK(pad.real({kControl | kShift, kPageUp}, false) == KeyBinding{kControl | kShift, kPageUp});
    CHECK(pad.hides(kLeftShift, 0x22A));
    CHECK_FALSE(pad.hides(kLeftShift, 0x2A));  // let go for real meanwhile
    CHECK(pad.real({kControl, kPageUp}, false) == KeyBinding{kControl, kPageUp});
    CHECK_FALSE(pad.hides(kPageUp, 0x49));
    CHECK(needs_pad_shift({kShift | kWin, kPad9}));
    CHECK_FALSE(needs_pad_shift({kWin, kPad9}));
    CHECK_FALSE(needs_pad_shift({kShift, kPageUp}));
}

TEST_CASE("Win+L is reserved") {
    CHECK(is_reserved({kWin, 'L'}));
    CHECK_FALSE(is_reserved({kControl, 'L'}));
}
