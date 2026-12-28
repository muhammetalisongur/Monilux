#pragma once

#include <windows.h>
#include <shellapi.h>

#include <string>

namespace monilux {

class Tray {
public:
    Tray() = default;
    Tray(const Tray&) = delete;
    Tray& operator=(const Tray&) = delete;
    ~Tray() { remove(); }

    // Also used to bring the icon back after Explorer restarts.
    bool add(HWND owner, UINT callback_message, HICON icon);
    void set_icon(HICON icon);
    void set_tip(const std::wstring& tip);
    void show_tip(bool show);  // the words stay for screen readers either way
    bool bounds(RECT& out) const;
    void notify(const std::wstring& text, bool silent = false);
    void remove();

private:
    NOTIFYICONDATAW data_{};
    bool added_ = false;
};

}  // namespace monilux
