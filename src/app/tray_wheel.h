#pragma once

#include <windows.h>

namespace monilux {

// The tray icon gets no wheel messages. A mouse hook exists only while the pointer is
// over the icon: it starts on the icon's mouse move and removes itself on leaving.
class TrayWheel {
public:
    // Posts `message` to `window` with WPARAM = wheel delta (signed), and with LPARAM = 1
    // once the pointer has left the icon.
    static void watch(HWND window, UINT message, const RECT& icon);
    static void stop();
};

}  // namespace monilux
