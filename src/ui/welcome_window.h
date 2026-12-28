#pragma once

#include <windows.h>

#include <functional>
#include <string>

#include "ui/canvas.h"

namespace monilux {

struct WelcomeText {
    std::wstring title, text, done, settings;
    std::wstring start;  // the box: start with Windows
    bool starts = true;  // ticked
    std::wstring steps[4];  // what the picture is showing
    bool rtl = false;
};

struct WelcomeCallbacks {
    std::function<void(bool)> start;  // left by one of its buttons: with the box ticked or not
    std::function<void()> settings;  // "open settings" was chosen
    std::function<void()> closed;    // however it was closed
};

// Shown once: where the tray icon is and how to keep it in sight. Its picture moves only
// while the window is in front, twice through, and every resource is released when it closes.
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
    // The real tray icon, its knob at the given level.
    void draw_tray_icon(D2D1_POINT_2F centre, float size, float level);
    void draw_shadow(const D2D1_RECT_F& rect, float radius, float strength);
    // 0 none, 1 settings, 2 done, 3 back, 4 forward, 5.. a step's dot, 20 the box
    int button_at(LPARAM lparam) const;
    std::uint32_t scene_time() const;
    void show_step(int step);  // wraps around at both ends
    void leave(bool settings);
    D2D1_RECT_F box_area() const;  // of the box with its words, in the middle
    void play(std::uint32_t from);
    void pause();

    WelcomeCallbacks callbacks_;
    WelcomeText text_;
    Canvas canvas_;
    HWND window_ = nullptr;
    UINT dpi_ = 96;
    bool light_ = false, backdrop_ = false, animations_ = true;
    std::uint64_t opened_ = 0;
    bool playing_ = false, finished_ = false;
    std::uint32_t still_ = 0;  // the moment shown while nothing moves
    int hover_ = 0;
    HICON icons_[11]{};  // one per step of the knob, loaded when first drawn
};

}  // namespace monilux
