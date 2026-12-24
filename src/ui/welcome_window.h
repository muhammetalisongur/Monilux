#pragma once

#include <windows.h>

#include <functional>
#include <string>

#include "ui/canvas.h"

namespace monilux {

struct WelcomeText {
    std::wstring title, text, done, settings;
    std::wstring steps[3];  // what the picture is showing
    bool rtl = false;
};

struct WelcomeCallbacks {
    std::function<void()> settings;  // "open settings" was chosen
    std::function<void()> closed;    // however it was closed
};

// Shown once: where the tray icon is and how to keep it in sight. Its picture moves only
// while the window is open, and every resource is released when it closes.
class WelcomeWindow {
public:
    explicit WelcomeWindow(WelcomeCallbacks callbacks) : callbacks_(std::move(callbacks)) {}
    WelcomeWindow(const WelcomeWindow&) = delete;
    WelcomeWindow& operator=(const WelcomeWindow&) = delete;
    ~WelcomeWindow() { close(); }

    void open(WelcomeText text);
    void close();

private:
    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam);
    void draw();
    void draw_scene(D2D1_POINT_2F origin);
    void draw_app_icon(D2D1_POINT_2F centre, float size);
    void draw_shadow(const D2D1_RECT_F& rect, float radius, float strength);
    int button_at(LPARAM lparam) const;  // 0 none, 1 settings, 2 done

    WelcomeCallbacks callbacks_;
    WelcomeText text_;
    Canvas canvas_;
    HWND window_ = nullptr;
    UINT dpi_ = 96;
    bool light_ = false, backdrop_ = false, animations_ = true;
    std::uint64_t opened_ = 0;
    int hover_ = 0;
};

}  // namespace monilux
