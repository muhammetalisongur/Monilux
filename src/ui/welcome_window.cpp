#include "ui/welcome_window.h"

#include <shellscalingapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <iterator>

#include "core/percent.h"
#include "core/flyout_layout.h"
#include "core/welcome_scene.h"
#include "platform/system.h"
#include "ui/level_drawing.h"
#include "../../res/resource.h"

namespace monilux {
namespace {

constexpr wchar_t kClass[] = L"Monilux.Welcome";
constexpr UINT_PTR kFrameTimer = 1;
// Software drawing costs real processor time: thirty frames a second, and not for ever.
constexpr UINT kFrameMs = 33;
constexpr std::uint32_t kPlayMs = 2 * kSceneLoopMs;
constexpr float kWidth = 520, kHeight = 616;
constexpr float kSceneTop = 106;
constexpr D2D1_RECT_F kSettingsButton{24, 564, 256, 598}, kDoneButton{264, 564, 496, 598};
constexpr float kBoxTop = 522, kBoxHeight = 30, kBoxSize = 18;
constexpr float kDots = kSceneTop + kSceneHeight + 16;
constexpr D2D1_RECT_F kBackButton{kWidth / 2 - 84, kDots - 12, kWidth / 2 - 52, kDots + 12};
constexpr D2D1_RECT_F kForwardButton{kWidth / 2 + 52, kDots - 12, kWidth / 2 + 84, kDots + 12};
constexpr float dot_x(int step) { return kWidth / 2 - 33 + step * 22.0f; }

D2D1_RECT_F rect(float l, float t, float r, float b) { return D2D1::RectF(l, t, r, b); }
bool inside(const D2D1_RECT_F& r, D2D1_POINT_2F p) { return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom; }

}  // namespace

void WelcomeWindow::open(WelcomeText text) {
    text_ = std::move(text);
    if (window_) {
        SetForegroundWindow(window_);
        return;
    }
    if (!canvas_.create()) return;
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{sizeof(window_class)};
    window_class.lpfnWndProc = proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_MONILUX));
    window_class.lpszClassName = kClass;
    RegisterClassExW(&window_class);

    POINT cursor{};
    GetCursorPos(&cursor);
    const HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    UINT x = 96, y = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &x, &y);
    dpi_ = x;
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    RECT frame{0, 0, MulDiv(static_cast<int>(kWidth), dpi_, 96), MulDiv(static_cast<int>(kHeight), dpi_, 96)};
    AdjustWindowRectExForDpi(&frame, style, FALSE, 0, dpi_);
    const int width = frame.right - frame.left, height = frame.bottom - frame.top;
    window_ = CreateWindowExW(0, kClass, L"Monilux", style, info.rcWork.left + (info.rcWork.right - info.rcWork.left - width) / 2,
                              info.rcWork.top + std::max(0L, (info.rcWork.bottom - info.rcWork.top - height) / 2), width, height,
                              nullptr, nullptr, instance, this);
    if (!window_) return;
    light_ = apps_are_light();
    animations_ = animations_enabled();
    backdrop_ = style_window(window_, light_, DWMSBT_MAINWINDOW);
    hover_ = 0;
    finished_ = playing_ = false;
    still_ = scene_step_still(kSceneSteps - 1);
    if (animations_) play(0);
    ShowWindow(window_, SW_SHOW);
    SetForegroundWindow(window_);
}

void WelcomeWindow::close() {
    if (window_) DestroyWindow(window_);
}

std::uint32_t WelcomeWindow::scene_time() const {
    return playing_ ? static_cast<std::uint32_t>(GetTickCount64() - opened_) : still_;
}

void WelcomeWindow::play(std::uint32_t from) {
    opened_ = GetTickCount64() - from;
    playing_ = true;
    SetTimer(window_, kFrameTimer, kFrameMs, nullptr);
}

void WelcomeWindow::pause() {
    if (!playing_) return;
    still_ = scene_time();
    playing_ = false;
    KillTimer(window_, kFrameTimer);
}

void WelcomeWindow::show_step(int step) {
    step = (step + kSceneSteps) % kSceneSteps;
    finished_ = false;
    if (animations_) play(scene_step_start(step));  // it plays on from there
    else still_ = scene_step_still(step);
    InvalidateRect(window_, nullptr, FALSE);
}

D2D1_RECT_F WelcomeWindow::box_area() const {
    const float width = std::min(canvas_.text_width(text_.start, Canvas::Font::text) + kBoxSize + 28, kWidth - 48);
    return rect((kWidth - width) / 2, kBoxTop, (kWidth + width) / 2, kBoxTop + kBoxHeight);
}

void WelcomeWindow::leave(bool settings) {
    const bool starts = text_.starts;
    DestroyWindow(window_);
    if (callbacks_.start) callbacks_.start(starts);
    if (settings && callbacks_.settings) callbacks_.settings();
}

void WelcomeWindow::draw() {
    const Palette colors = palette(light_, backdrop_);
    const int step = welcome_scene(scene_time()).step;
    canvas_.clear(colors.background);
    canvas_.text(text_.title, rect(24, 14, kWidth - 24, 48), Canvas::Font::title, colors.text, Canvas::Align::center);
    canvas_.text(text_.text, rect(40, 52, kWidth - 40, 100), Canvas::Font::text, colors.secondary, Canvas::Align::center, true);
    draw_scene({24, kSceneTop});

    // Which part of the picture is playing, and what it shows.
    for (int i = 0; i < kSceneSteps; ++i) {
        const float x = dot_x(i);
        canvas_.fill(rect(x - (i == step ? 8 : 3), kDots - 3, x + (i == step ? 8 : 3), kDots + 3), 3,
                     i == step ? colors.high : hover_ == 5 + i ? colors.secondary : colors.track);
    }
    // Back and forward; the arrows point the other way where the layout is mirrored.
    for (const int which : {3, 4}) {
        const D2D1_RECT_F& r = which == 3 ? kBackButton : kForwardButton;
        auto fill = colors.hover;
        if (hover_ == which) fill.a *= 2;
        canvas_.fill(r, 6, fill);
        canvas_.glyph((which == 3) != text_.rtl ? L'\uE76B' : L'\uE76C', {(r.left + r.right) / 2, kDots}, 12, colors.text);
    }
    // The arrow of the taskbar itself, as under the pointer there; without an edge, so that nobody presses it here.
    canvas_.text_with_symbol(text_.steps[step], rect(30, kDots + 22, kWidth - 30, 520), L'\uE70E', colors.text, colors.hover);
    const auto button = [&](const D2D1_RECT_F& r, const std::wstring& label, bool primary, bool hot) {
        auto fill = primary ? (hot ? colors.sun : colors.high) : colors.hover;
        if (!primary && hot) fill.a *= 2;
        canvas_.fill(r, 6, fill);
        canvas_.text(label, r, Canvas::Font::text, primary ? D2D1::ColorF(0x1B1B1F) : colors.text, Canvas::Align::center);
    };
    const D2D1_RECT_F area = box_area();
    if (hover_ == 20) canvas_.fill(area, 6, colors.hover);
    const float middle = (area.top + area.bottom) / 2, left = area.left + 8;
    const auto box = rect(left, middle - kBoxSize / 2, left + kBoxSize, middle + kBoxSize / 2);
    if (text_.starts) {
        canvas_.fill(box, 4, colors.high);
        canvas_.glyph(L'\uE73E', {left + kBoxSize / 2, middle}, 12, D2D1::ColorF(0x1B1B1F));
    } else {
        canvas_.outline(box, 4, colors.secondary);
    }
    canvas_.text(text_.start, rect(left + kBoxSize + 10, area.top, area.right, area.bottom), Canvas::Font::text, colors.text);
    button(kSettingsButton, text_.settings, false, hover_ == 1);
    button(kDoneButton, text_.done, true, hover_ == 2);
}

void WelcomeWindow::draw_tray_icon(D2D1_POINT_2F centre, float size, float level) {
    const int step = std::clamp(static_cast<int>(std::lround(level * 10)), 0, 10);
    if (!icons_[step]) {
        const int resource = IDI_TRAY_FIRST + tray_icon_index(false, false, step * 10);
        icons_[step] = static_cast<HICON>(
            LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(resource), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
    }
    const float half = size / 2;
    canvas_.image(icons_[step], rect(centre.x - half, centre.y - half, centre.x + half, centre.y + half));
}

void WelcomeWindow::draw_shadow(const D2D1_RECT_F& r, float radius, float strength) {
    for (int i = 6; i >= 1; --i) {
        canvas_.fill(rect(r.left - i, r.top - i + 3, r.right + i, r.bottom + i + 3), radius + i,
                     D2D1::ColorF(0x000000, 0.035f * strength));
    }
}

// The corner of a Windows desktop, close up. It is mirrored in right-to-left languages, as
// Windows itself is.
void WelcomeWindow::draw_scene(D2D1_POINT_2F origin) {
    const Palette colors = palette(light_, backdrop_);
    const auto elapsed = scene_time();
    const SceneFrame frame = welcome_scene(elapsed);
    const auto at = [&](float x, float y) { return D2D1::Point2F(origin.x + x, origin.y + y); };
    const auto box = [&](float l, float t, float r, float b) {
        return rect(origin.x + l, origin.y + t, origin.x + r, origin.y + b);
    };
    const auto white = D2D1::ColorF(0xFFFFFF);
    const auto faint = [](float alpha) { return D2D1::ColorF(0xFFFFFF, alpha); };
    const auto panel = D2D1::ColorF(0x2C2C2C);
    const auto quad = [&](std::initializer_list<D2D1_POINT_2F> corners, const D2D1_COLOR_F& color) {
        canvas_.polygon(corners.begin(), static_cast<int>(corners.size()), color, D2D1::ColorF(0, 0.0f));
    };

    canvas_.clip(box(0, 0, kSceneWidth, kSceneHeight));
    // Wallpaper: the window of light.
    canvas_.shade(box(0, 0, kSceneWidth, kSceneHeight), 8, D2D1::ColorF(0x0067D6), D2D1::ColorF(0x0A3A9C));
    quad({at(0, 0), at(64, 0), at(150, 74), at(0, 58)}, D2D1::ColorF(0x7FD0FF, 0.16f));
    quad({at(0, 140), at(150, 122), at(330, 190), at(0, 232)}, D2D1::ColorF(0x2E9BFF, 0.14f));
    quad({at(20, 18), at(52, 14), at(52, 64), at(20, 62)}, D2D1::ColorF(0x39A8F5));
    quad({at(56, 13), at(150, 0), at(150, 68), at(56, 64)}, D2D1::ColorF(0x47B7FA));
    quad({at(20, 66), at(52, 68), at(52, 112), at(20, 106)}, D2D1::ColorF(0x2F9CEC));
    quad({at(56, 69), at(150, 73), at(150, 126), at(56, 113)}, D2D1::ColorF(0x3AAAF3));
    // The screen itself follows the brightness.
    canvas_.fill(box(0, 0, kSceneWidth, kSceneHeight), 8, D2D1::ColorF(0x000000, std::clamp((0.9f - frame.level) * 0.75f, 0.0f, 0.6f)));

    // Taskbar: ^, cloud, network, volume, clock, notifications.
    constexpr float kBar = kTaskbarTop, kMiddle = 306;
    canvas_.fill(box(0, kBar, kSceneWidth, kSceneHeight), 0, D2D1::ColorF(0x1A1A1D));
    const float chevron = kSceneArrow.x - 30 * frame.room;
    canvas_.glyph(L'\uE70E', at(chevron, kMiddle), 13, white);
    canvas_.glyph(L'\uE753', at(298, kMiddle), 18, white);
    canvas_.glyph(L'\uE701', at(326, kMiddle), 16, white);
    canvas_.glyph(L'\uE767', at(350, kMiddle), 16, white);
    canvas_.text(L"9:41", box(360, 288, 430, 306), Canvas::Font::caption, white, Canvas::Align::trailing);
    canvas_.text(L"24.12.2026", box(360, 306, 430, 324), Canvas::Font::caption, white, Canvas::Align::trailing);
    canvas_.glyph(L'\uEA8F', at(450, kMiddle), 16, white);

    // Hidden icons.
    if (frame.popup > 0) {
        const float lift = (1 - frame.popup) * 12;
        canvas_.fade(frame.popup);
        const auto card = box(202, 186 + lift, 334, 276 + lift);
        draw_shadow(card, 8, frame.popup);
        canvas_.fill(card, 8, panel);
        if (frame.pressed == 0 && std::abs(frame.pointer.x - kSceneInPopup.x) < 16 && std::abs(frame.pointer.y - kSceneInPopup.y) < 16) {
            canvas_.fill(box(292, 232 + lift, 332, 272 + lift), 6, faint(0.09f));
        }
        canvas_.glyph(L'\uE88E', at(224, 210 + lift), 19, white);  // a USB drive
        canvas_.fill(box(261, 199 + lift, 275, 221 + lift), 7, D2D1::ColorF(0x0A7AE0));
        canvas_.glyph(L'\uE702', at(268, 210 + lift), 15, white);
        canvas_.glyph(L'\uE83D', at(312, 210 + lift), 19, D2D1::ColorF(0x4CC38A));  // security
        canvas_.glyph(L'\uE720', at(224, 252 + lift), 18, white);                   // microphone
        canvas_.glyph(L'\uE895', at(268, 252 + lift), 18, D2D1::ColorF(0xF2B134));  // sync
        canvas_.fade(1);
    }

    // The brightness window, as it is, coming out from behind the taskbar.
    if (frame.flyout > 0) {
        const Palette dark = palette(false, false);
        const RowShapes rows(2);
        const float height = static_cast<float>(flyout_height(rows, 0));
        const ScenePoint corner = scene_panel();
        const float lift = (1 - frame.flyout) * (kBar - corner.y);
        const auto area = [](const Rect& r) {
            return rect(static_cast<float>(r.left), static_cast<float>(r.top), static_cast<float>(r.right), static_cast<float>(r.bottom));
        };
        canvas_.clip(box(0, 0, kSceneWidth, kBar));
        draw_shadow(box(corner.x, corner.y + lift, corner.x + kPanelScale * flyout::kWidth, corner.y + lift + kPanelScale * height), 7, frame.flyout);
        canvas_.place(at(corner.x, corner.y + lift), kPanelScale, static_cast<float>(flyout::kWidth));
        const auto whole = rect(0, 0, static_cast<float>(flyout::kWidth), height);
        canvas_.fill(whole, 9, D2D1::ColorF(0x29292C));  // as it is over a dark picture
        for (int row = 0; row < 2; ++row) {
            const float level = row ? frame.other : frame.level;
            const auto card = area(card_rect(rows, row)), slider = area(slider_rect(rows, row));
            const float right = static_cast<float>(flyout::kWidth - flyout::kPadding), top = card.top + 10, bottom = card.top + 34;
            canvas_.fill(card, 9, dark.card);
            draw_level_sun(canvas_, {flyout::kPadding + 9.0f, (top + bottom) / 2}, level, dark);
            canvas_.text(row ? L"Monitor 2" : L"Monitor 1", rect(flyout::kPadding + 28.0f, top, right - 102, bottom), Canvas::Font::strong, dark.text);
            canvas_.text(percent_text(static_cast<int>(std::lround(level * 100))), rect(right - 72, top, right - 24, bottom),
                         Canvas::Font::text, dark.secondary, Canvas::Align::trailing);
            const auto pair = area(pair_rect(rows, row));
            canvas_.glyph(L'\uE71B', {(pair.left + pair.right) / 2, (pair.top + pair.bottom) / 2}, 14, dark.secondary);
            canvas_.glyph(L'\uE70D', {right - 7, (top + bottom) / 2}, 11, dark.secondary);
            const bool held = !row && frame.pressed > 0;
            draw_level_slider(canvas_, {static_cast<float>(thumb_x(0, false)), static_cast<float>(thumb_x(100, false)), (slider.top + slider.bottom) / 2, level,
                                        6, flyout::kThumbRadius, held ? 1.0f : 0.0f, held}, dark);
        }
        const float strip = height - flyout::kFooterHeight;
        canvas_.fill(rect(0, strip, whole.right, height), 9, D2D1::ColorF(0x000000, 0.2f));
        const auto button = [&](int slot, bool at_end, wchar_t symbol) {
            const auto r = area(footer_button_rect(rows, 0, slot, at_end));
            canvas_.fill(r, 8, dark.hover);
            canvas_.glyph(symbol, {(r.left + r.right) / 2, (r.top + r.bottom) / 2}, 16, dark.text);
        };
        // What a new installation shows, in the same order.
        constexpr wchar_t kFirst[] = {L'\uE7E8', L'\uE708', L'\uE71B', L'\uE7B3'};
        for (int i = 0; i < static_cast<int>(std::size(kFirst)); ++i) button(i, false, kFirst[i]);
        button(0, true, L'\uE713');
        canvas_.outline(rect(0.5f, 0.5f, whole.right - 0.5f, height - 0.5f), 9, faint(0.12f), 1);
        canvas_.restore();
        canvas_.unclip();
    }

    // Our icon: among the hidden ones, under the pointer, or in its new place.
    if (frame.moved && std::abs(frame.pointer.x - kSceneOnTaskbar.x) < 12 && std::abs(frame.pointer.y - kSceneOnTaskbar.y) < 12) {
        canvas_.fill(box(kSceneOnTaskbar.x - 15, 289, kSceneOnTaskbar.x + 15, 323), 5, faint(0.10f));
    }
    if (frame.landed > 0) {
        canvas_.circle(at(kSceneOnTaskbar.x, kSceneOnTaskbar.y), 12 + 10 * frame.landed, D2D1::ColorF(0xFB923C, 0.25f * frame.landed));
    }
    const float seen = frame.moved || frame.dragging ? 1.0f : frame.popup;
    if (seen > 0) {
        canvas_.fade(frame.dragging ? 0.85f : seen);
        draw_tray_icon(at(frame.icon.x, frame.icon.y), 22, frame.level);
        canvas_.fade(1);
    }

    // What the wheel does: the tooltip and a mouse beside the pointer.
    if (frame.wheel > 0) {
        canvas_.fade(frame.wheel);
        const auto tip = box(kSceneOnTaskbar.x - 62, 250, kSceneOnTaskbar.x + 62, 276);
        draw_shadow(tip, 5, frame.wheel);
        canvas_.fill(tip, 5, panel);
        canvas_.text(L"Monilux - " + percent_text(static_cast<int>(std::lround(frame.level * 100))), tip,
                     Canvas::Font::caption, white, Canvas::Align::center);
        const auto mouse = box(338, 246, 360, 278);
        draw_shadow(mouse, 11, frame.wheel);
        canvas_.fill(mouse, 11, white);
        const float roll = static_cast<float>((elapsed % 400)) / 400.0f;  // the wheel turns downwards
        canvas_.fill(box(347.5f, 251 + 5 * roll, 350.5f, 258 + 5 * roll), 1.5f, D2D1::ColorF(0xF97316, 1 - roll * 0.6f));
        canvas_.line(at(345, 270), at(349, 273), D2D1::ColorF(0x444450), 1.5f);
        canvas_.line(at(349, 273), at(353, 270), D2D1::ColorF(0x444450), 1.5f);
        canvas_.fade(1);
    }

    // A ring spreads from every click.
    if (frame.ripple >= 0) {
        const auto centre = at(frame.click.x, frame.click.y);
        const float radius = 4 + 18 * frame.ripple;
        canvas_.outline(rect(centre.x - radius, centre.y - radius, centre.x + radius, centre.y + radius), radius,
                        D2D1::ColorF(0xFFFFFF, 1 - frame.ripple), 2);
    }

    // The pointer: smaller while pressed, with its shadow.
    const D2D1_POINT_2F tip = at(frame.pointer.x, frame.pointer.y);
    const float size = frame.pressed > 0 ? 0.9f : 1.0f;
    const auto arrow = [&](float dx, float dy, const D2D1_COLOR_F& fill, const D2D1_COLOR_F& edge) {
        const D2D1_POINT_2F shape[] = {{0, 0}, {0, 20}, {5, 15.5f}, {8.5f, 23}, {12, 21.5f}, {8.5f, 14}, {15, 14}};
        D2D1_POINT_2F points[std::size(shape)];
        for (std::size_t i = 0; i < std::size(shape); ++i) {
            points[i] = {tip.x + dx + shape[i].x * size, tip.y + dy + shape[i].y * size};
        }
        canvas_.polygon(points, static_cast<int>(std::size(points)), fill, edge);
    };
    arrow(2, 3, D2D1::ColorF(0x000000, 0.25f), D2D1::ColorF(0x000000, 0.0f));
    arrow(0, 0, white, D2D1::ColorF(0x111114));
    canvas_.unclip();
}
int WelcomeWindow::button_at(LPARAM lparam) const {
    D2D1_POINT_2F at{GET_X_LPARAM(lparam) * 96.0f / dpi_, GET_Y_LPARAM(lparam) * 96.0f / dpi_};
    if (text_.rtl) at.x = kWidth - at.x;
    if (inside(kSettingsButton, at)) return 1;
    if (inside(kDoneButton, at)) return 2;
    if (inside(box_area(), at)) return 20;
    if (inside(kBackButton, at)) return 3;
    if (inside(kForwardButton, at)) return 4;
    for (int i = 0; i < kSceneSteps; ++i) {
        if (inside(rect(dot_x(i) - 11, kDots - 10, dot_x(i) + 11, kDots + 10), at)) return 5 + i;
    }
    return 0;
}

LRESULT CALLBACK WelcomeWindow::proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        auto* self = static_cast<WelcomeWindow*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<WelcomeWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self && self->window_ == window ? self->handle(message, wparam, lparam)
                                           : DefWindowProcW(window, message, wparam, lparam);
}

LRESULT WelcomeWindow::handle(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_SETTINGCHANGE:
        if (lparam && lstrcmpW(reinterpret_cast<const wchar_t*>(lparam), L"ImmersiveColorSet") == 0) {
            light_ = apps_are_light();
            backdrop_ = style_window(window_, light_, DWMSBT_MAINWINDOW);
            InvalidateRect(window_, nullptr, FALSE);
        }
        return DefWindowProcW(window_, message, wparam, lparam);
    case WM_PAINT:
        canvas_.paint(window_, dpi_, kWidth, text_.rtl, [this] { draw(); });
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        if (scene_time() >= kPlayMs) {  // rest on the last step; the arrows start it again
            pause();
            finished_ = true;
            still_ = scene_step_still(kSceneSteps - 1);
        }
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    case WM_ACTIVATE:
        // Behind other windows, or minimised, it holds still.
        if (LOWORD(wparam) == WA_INACTIVE) pause();
        else if (animations_ && !finished_ && !playing_ && !HIWORD(wparam)) play(still_);
        return DefWindowProcW(window_, message, wparam, lparam);
    case WM_MOUSEMOVE:
        if (const int over = button_at(lparam); over != hover_) {
            hover_ = over;
            InvalidateRect(window_, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONUP: {
        const int button = button_at(lparam);
        if (button == 0) return 0;
        const int step = welcome_scene(scene_time()).step;
        if (button == 20) {
            text_.starts = !text_.starts;
            InvalidateRect(window_, nullptr, FALSE);
        } else if (button >= 5) show_step(button - 5);
        else if (button >= 3) show_step(step + (button == 3 ? -1 : 1));
        else leave(button == 1);
        return 0;
    }
    case WM_KEYDOWN:
        if (wparam == VK_ESCAPE) {
            DestroyWindow(window_);
        } else if (wparam == VK_RETURN) {
            leave(false);
        } else if (wparam == VK_SPACE) {
            text_.starts = !text_.starts;
            InvalidateRect(window_, nullptr, FALSE);
        } else if (wparam == VK_LEFT || wparam == VK_RIGHT) {
            const bool forward = (wparam == VK_RIGHT) != text_.rtl;
            show_step(welcome_scene(scene_time()).step + (forward ? 1 : -1));
        }
        return 0;
    case WM_DPICHANGED: {
        dpi_ = HIWORD(wparam);
        const auto* suggested = reinterpret_cast<const RECT*>(lparam);
        SetWindowPos(window_, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                     suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_DESTROY:
        pause();
        window_ = nullptr;
        canvas_.release();
        for (HICON& icon : icons_) {
            if (icon) DestroyIcon(icon);
            icon = nullptr;
        }
        if (callbacks_.closed) callbacks_.closed();
        return 0;
    default:
        return DefWindowProcW(window_, message, wparam, lparam);
    }
}

}  // namespace monilux
