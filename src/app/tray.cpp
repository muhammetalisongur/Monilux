#include "app/tray.h"

#include <strsafe.h>

namespace monilux {

bool Tray::add(HWND owner, UINT callback_message, HICON icon) {
    data_ = {};
    data_.cbSize = sizeof(data_);
    data_.hWnd = owner;
    data_.uID = 1;
    data_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    data_.uCallbackMessage = callback_message;
    data_.hIcon = icon;
    StringCchCopyW(data_.szTip, ARRAYSIZE(data_.szTip), L"Monilux");
    added_ = Shell_NotifyIconW(NIM_ADD, &data_) != FALSE;
    if (added_) {
        data_.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &data_);
    }
    return added_;
}

void Tray::set_icon(HICON icon) {
    data_.hIcon = icon;
    if (added_) Shell_NotifyIconW(NIM_MODIFY, &data_);
}

void Tray::set_tip(const std::wstring& tip) {
    StringCchCopyW(data_.szTip, ARRAYSIZE(data_.szTip), tip.c_str());
    if (added_) Shell_NotifyIconW(NIM_MODIFY, &data_);
}

void Tray::show_tip(bool show) {
    if (show) data_.uFlags |= NIF_SHOWTIP;
    else data_.uFlags &= ~static_cast<UINT>(NIF_SHOWTIP);
    if (added_) Shell_NotifyIconW(NIM_MODIFY, &data_);
}

void Tray::notify(const std::wstring& text, bool silent) {
    if (!added_) return;
    NOTIFYICONDATAW data = data_;
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = silent ? NIIF_NOSOUND : 0;
    StringCchCopyW(data.szInfoTitle, ARRAYSIZE(data.szInfoTitle), L"Monilux");
    StringCchCopyW(data.szInfo, ARRAYSIZE(data.szInfo), text.c_str());
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

bool Tray::bounds(RECT& out) const {
    NOTIFYICONIDENTIFIER id{sizeof(id)};
    id.hWnd = data_.hWnd;
    id.uID = data_.uID;
    return added_ && SUCCEEDED(Shell_NotifyIconGetRect(&id, &out));
}

void Tray::remove() {
    if (added_) {
        Shell_NotifyIconW(NIM_DELETE, &data_);
        added_ = false;
    }
}

}  // namespace monilux
