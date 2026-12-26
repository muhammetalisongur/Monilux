#pragma once

#include <windows.h>

#include <string>

namespace monilux {

struct CleaningText {
    std::wstring title, finish;  // what is going on, and the button that ends it
    bool rtl = false;
};

// Every screen goes black and the keyboard does nothing until the time is up or the button is
// clicked; then `message` is posted to `window`. Ctrl+Alt+Del and Win+L stay with Windows.
bool start_cleaning(int seconds, const CleaningText& text, HWND window, UINT message);
void stop_cleaning();
bool cleaning();

}  // namespace monilux
