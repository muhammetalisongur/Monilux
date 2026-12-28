#pragma once

#include <windows.h>

#include <string>

namespace monilux {

// The words over the tray icon while the wheel is turned. Those of Windows wait until the pointer
// has rested on the icon, which is too late for a level that is changing. Exists only while shown.
class TrayTip {
public:
    TrayTip() = default;
    TrayTip(const TrayTip&) = delete;
    TrayTip& operator=(const TrayTip&) = delete;
    ~TrayTip() { hide(); }

    void show(HWND owner, const std::wstring& text, const RECT& icon, bool dark, bool rtl);
    void hide();
    bool shown() const { return window_ != nullptr; }

private:
    HWND window_ = nullptr;
};

}  // namespace monilux
