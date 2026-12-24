#include "ui/welcome_window.h"

#include <shellscalingapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "core/welcome_scene.h"
#include "platform/system.h"
#include "../../res/resource.h"

namespace monilux {
namespace {

constexpr wchar_t kClass[] = L"Monilux.Welcome";
constexpr UINT_PTR kFrameTimer = 1;
constexpr float kWidth = 520, kHeight = 540;
constexpr float kSceneTop = 108;
constexpr D2D1_RECT_F kSettingsButton{24, 488, 256, 522}, kDoneButton{264, 488, 496, 522};
constexpr std::uint32_t kStillFrame = 5200;  // without animations: the icon in place, its window open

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
    opened_ = GetTickCount64();
    hover_ = 0;
    if (animations_) SetTimer(window_, kFrameTimer, 16, nullptr);
    ShowWindow(window_, SW_SHOW);
    SetForegroundWindow(window_);
}

void WelcomeWindow::close() {
    if (window_) DestroyWindow(window_);
}

void WelcomeWindow::draw() {
    const Palette colors = palette(light_, backdrop_);
    const auto elapsed = animations_ ? static_cast<std::uint32_t>(GetTickCount64() - opened_) : kStillFrame;
    const int step = welcome_scene(elapsed).step;
    canvas_.clear(colors.background);
    canvas_.text(text_.title, rect(24, 14, kWidth - 24, 48), Canvas::Font::title, colors.text, Canvas::Align::center);
    canvas_.text(text_.text, rect(40, 52, kWidth - 40, 100), Canvas::Font::text, colors.secondary, Canvas::Align::center, true);
    draw_scene({24, kSceneTop});

    // Which part of the picture is playing, and what it shows.
    constexpr float kDots = kSceneTop + kSceneHeight + 16;
    for (int i = 0; i < 3; ++i) {
        const float x = kWidth / 2 - 22 + i * 22.0f;
        canvas_.fill(rect(x - (i == step ? 8 : 3), kDots - 3, x + (i == step ? 8 : 3), kDots + 3), 3,
                     i == step ? colors.high : colors.track);
    }
    canvas_.text(text_.steps[step], rect(40, kDots + 14, kWidth - 40, 480), Canvas::Font::text, colors.text, Canvas::Align::center,
                 true);

    const auto button = [&](const D2D1_RECT_F& r, const std::wstring& label, bool primary, bool hot) {
        auto fill = primary ? (hot ? colors.sun : colors.high) : colors.hover;
        if (!primary && hot) fill.a *= 2;
        canvas_.fill(r, 6, fill);
        canvas_.text(label, r, Canvas::Font::text, primary ? D2D1::ColorF(0x1B1B1F) : colors.text, Canvas::Align::center);
    };
    button(kSettingsButton, text_.settings, false, hover_ == 1);
    button(kDoneButton, text_.done, true, hover_ == 2);
}

// Our icon: a sun over a small slider, on the two colours of the levels.
void WelcomeWindow::draw_app_icon(D2D1_POINT_2F centre, float size) {
    const Palette colors = palette(light_, backdrop_);
    const float half = size / 2;
    canvas_.shade(rect(centre.x - half, centre.y - half, centre.x + half, centre.y + half), size * 0.26f,
                  D2D1::ColorF(0x7C3AED), D2D1::ColorF(0xF97316));
    canvas_.circle({centre.x, centre.y - size * 0.1f}, size * 0.18f, colors.thumb);
    for (int ray = 0; ray < 5; ++ray) {
        const float angle = 3.14159f * (1.0f + ray / 4.0f);
        const float x = std::cos(angle), y = std::sin(angle);
        canvas_.line({centre.x + x * size * 0.25f, centre.y - size * 0.1f + y * size * 0.25f},
                     {centre.x + x * size * 0.33f, centre.y - size * 0.1f + y * size * 0.33f}, colors.thumb, size * 0.06f);
    }
    canvas_.line({centre.x - size * 0.28f, centre.y + size * 0.26f}, {centre.x + size * 0.28f, centre.y + size * 0.26f},
                 colors.thumb, size * 0.09f);
    canvas_.circle({centre.x + size * 0.08f, centre.y + size * 0.26f}, size * 0.09f, colors.thumb);
}

void WelcomeWindow::draw_shadow(const D2D1_RECT_F& r, float radius, float strength) {
    for (int i = 6; i >= 1; --i) {
        canvas_.fill(rect(r.left - i, r.top - i + 4, r.right + i, r.bottom + i + 4), radius + i,
                     D2D1::ColorF(0x000000, 0.035f * strength));
    }
}

// A small Windows 11 desktop. It is mirrored in right-to-left languages, as Windows itself is.
void WelcomeWindow::draw_scene(D2D1_POINT_2F origin) {
    const Palette colors = palette(light_, backdrop_);
    const auto elapsed = animations_ ? static_cast<std::uint32_t>(GetTickCount64() - opened_) : kStillFrame;
    const SceneFrame frame = welcome_scene(elapsed);
    const auto at = [&](float x, float y) { return D2D1::Point2F(origin.x + x, origin.y + y); };
    const auto box = [&](float l, float t, float r, float b) {
        return rect(origin.x + l, origin.y + t, origin.x + r, origin.y + b);
    };
    const auto ink = light_ ? D2D1::ColorF(0x1B1B1F) : D2D1::ColorF(0xFFFFFF);
    const auto panel = light_ ? D2D1::ColorF(0xF9F9FB) : D2D1::ColorF(0x2B2B31);
    const auto faint = [&](float alpha) {
        auto color = ink;
        color.a = alpha;
        return color;
    };

    canvas_.clip(box(0, 0, kSceneWidth, kSceneHeight));
    // Wallpaper: a blue sky with a soft bloom.
    canvas_.shade(box(0, 0, kSceneWidth, kSceneHeight), 10, D2D1::ColorF(light_ ? 0x9CC7F5 : 0x10254F),
                  D2D1::ColorF(light_ ? 0xD9ECFF : 0x1D4E9E));
    for (int i = 0; i < 4; ++i) {
        canvas_.circle(at(150.0f + i * 14, 150.0f - i * 8), 110.0f - i * 22, D2D1::ColorF(0x60A5FA, 0.10f + i * 0.03f));
    }
    // The screen's own brightness: the whole desktop follows the slider.
    canvas_.fill(box(0, 0, kSceneWidth, kSceneHeight), 10, D2D1::ColorF(0x000000, std::max(0.0f, 0.8f - frame.level) * 0.85f));

    // Taskbar: start, search, apps; then ^, network, volume and the clock.
    canvas_.fill(box(0, 242, kSceneWidth, kSceneHeight), 0, light_ ? D2D1::ColorF(0xEFF2F8) : D2D1::ColorF(0x1C1C22));
    for (int i = 0; i < 4; ++i) {
        const float x = 92 + (i % 2) * 9.0f, y = 257 + (i / 2) * 9.0f;
        canvas_.fill(box(x, y, x + 8, y + 8), 1, D2D1::ColorF(0x2F9BF4));
    }
    canvas_.fill(box(120, 254, 196, 278), 12, faint(0.08f));
    canvas_.text(L"\uE721", box(126, 254, 148, 278), Canvas::Font::icon, faint(0.6f), Canvas::Align::center);
    const unsigned apps[] = {0xF2B134, 0x22A7F0, 0x34C38F, 0x8B5CF6};
    for (int i = 0; i < 4; ++i) {
        const float x = 206 + i * 26.0f;
        canvas_.shade(box(x, 257, x + 18, 275), 4, D2D1::ColorF(apps[i]), D2D1::ColorF(apps[i], 0.75f));
    }
    canvas_.line(at(206, 284), at(214, 284), faint(0.45f), 2);
    canvas_.text(L"\uE70E", box(kSceneArrow.x - 10, 254, kSceneArrow.x + 10, 278), Canvas::Font::icon, ink, Canvas::Align::center);
    canvas_.text(L"\uE701", box(370, 254, 390, 278), Canvas::Font::icon, ink, Canvas::Align::center);
    canvas_.text(L"\uE767", box(390, 254, 410, 278), Canvas::Font::icon, ink, Canvas::Align::center);
    canvas_.text(L"10:24", box(414, 249, 462, 265), Canvas::Font::caption, ink, Canvas::Align::trailing);
    canvas_.text(L"24.12", box(414, 265, 462, 281), Canvas::Font::caption, ink, Canvas::Align::trailing);
    if (frame.dragging) {  // where it can be dropped
        canvas_.fill(box(kSceneOnTaskbar.x - 13, 253, kSceneOnTaskbar.x + 13, 279), 6, faint(0.10f));
        canvas_.outline(box(kSceneOnTaskbar.x - 13, 253, kSceneOnTaskbar.x + 13, 279), 6, colors.high, 1.5f);
    }

    // Hidden icons.
    if (frame.popup > 0) {
        const float lift = (1 - frame.popup) * 14;
        canvas_.fade(frame.popup);
        const auto card = box(268, 166 + lift, 368, 232 + lift);
        draw_shadow(card, 8, frame.popup);
        canvas_.fill(card, 8, panel);
        const std::pair<float, unsigned> others[] = {{290.0f, 0x34C38Fu}, {314.0f, 0x22A7F0u}, {338.0f, 0xEF4444u}};
        for (const auto& [x, color] : others) canvas_.fill(box(x - 8, 180 + lift, x + 8, 196 + lift), 4, D2D1::ColorF(color));
        canvas_.circle(at(290, 208 + lift), 8, faint(0.35f));
        canvas_.fill(box(306, 200 + lift, 322, 216 + lift), 4, D2D1::ColorF(0xF2B134));
        canvas_.fade(1);
    }

    // The brightness window.
    if (frame.flyout > 0) {
        const float lift = (1 - frame.flyout) * 40;
        canvas_.fade(frame.flyout);
        const auto card = box(270, 92 + lift, 464, 234 + lift);
        draw_shadow(card, 10, frame.flyout);
        canvas_.fill(card, 10, panel);
        draw_app_icon(at(290, 110 + lift), 16);
        canvas_.text(L"Monilux", box(304, 100 + lift, 420, 120 + lift), Canvas::Font::strong, ink);
        const auto slider = [&](float y, float level, const wchar_t* number) {
            canvas_.text(number, box(284, y - 30, 380, y - 12), Canvas::Font::caption, faint(0.65f));
            canvas_.text(std::to_wstring(static_cast<int>(level * 100 + 0.5f)) + L"%", box(390, y - 30, 450, y - 12),
                         Canvas::Font::caption, faint(0.65f), Canvas::Align::trailing);
            const float x = kSliderLeft + (kSliderRight - kSliderLeft) * level;
            canvas_.line(at(kSliderLeft, y), at(kSliderRight, y), faint(0.16f), 5);
            canvas_.gradient(at(kSliderLeft, y), at(x, y), colors.low, colors.high, 5);
            canvas_.circle(at(x, y), 8, colors.thumb);
            canvas_.circle(at(x, y), 3.5f, colors.high);
        };
        slider(kSliderY + lift, frame.level, L"1");
        slider(206 + lift, frame.level, L"2");
        canvas_.fade(1);
    }

    // Glow where the icon landed.
    if (frame.landed > 0) {
        for (int i = 3; i >= 1; --i) {
            auto glow = colors.high;
            glow.a = 0.16f * frame.landed;
            canvas_.circle(at(kSceneOnTaskbar.x, kSceneOnTaskbar.y), 8.0f + i * 5 * frame.landed, glow);
        }
    }
    const float seen = frame.moved || frame.dragging ? 1.0f : frame.popup;
    if (seen > 0) {
        canvas_.fade(seen);
        const auto where = at(frame.icon.x, frame.icon.y);
        if (frame.dragging) draw_shadow(rect(where.x - 11, where.y - 11, where.x + 11, where.y + 11), 6, 2);
        draw_app_icon(where, frame.dragging ? 23.0f : 18.0f);
        canvas_.fade(1);
    }

    // A ring spreads from every click.
    if (frame.ripple >= 0) {
        auto ring = D2D1::ColorF(0xFFFFFF, 1 - frame.ripple);
        const auto centre = at(frame.click.x, frame.click.y);
        const float radius = 4 + 22 * frame.ripple;
        canvas_.outline(rect(centre.x - radius, centre.y - radius, centre.x + radius, centre.y + radius), radius, ring, 2);
        ring.a *= 0.3f;
        canvas_.circle(centre, radius * 0.6f, ring);
    }

    // The pointer: smaller while pressed, with its shadow.
    const D2D1_POINT_2F tip = at(frame.pointer.x, frame.pointer.y);
    const float size = frame.pressed > 0 ? 0.88f : 1.0f;
    const auto arrow = [&](float dx, float dy, const D2D1_COLOR_F& fill, const D2D1_COLOR_F& edge) {
        const D2D1_POINT_2F shape[] = {{0, 0}, {0, 20}, {5, 15.5f}, {8.5f, 23}, {12, 21.5f}, {8.5f, 14}, {15, 14}};
        D2D1_POINT_2F points[std::size(shape)];
        for (std::size_t i = 0; i < std::size(shape); ++i) {
            points[i] = {tip.x + dx + shape[i].x * size, tip.y + dy + shape[i].y * size};
        }
        canvas_.polygon(points, static_cast<int>(std::size(points)), fill, edge);
    };
    arrow(2, 3, D2D1::ColorF(0x000000, 0.25f), D2D1::ColorF(0x000000, 0.0f));
    arrow(0, 0, D2D1::ColorF(0xFFFFFF), D2D1::ColorF(0x111114));
    canvas_.unclip();
}

int WelcomeWindow::button_at(LPARAM lparam) const {
    D2D1_POINT_2F at{GET_X_LPARAM(lparam) * 96.0f / dpi_, GET_Y_LPARAM(lparam) * 96.0f / dpi_};
    if (text_.rtl) at.x = kWidth - at.x;
    return inside(kSettingsButton, at) ? 1 : inside(kDoneButton, at) ? 2 : 0;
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
    case WM_PAINT:
        canvas_.paint(window_, dpi_, kWidth, text_.rtl, [this] { draw(); });
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        // Nothing to draw for while minimised.
        if (!IsIconic(window_)) InvalidateRect(window_, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE:
        if (const int over = button_at(lparam); over != hover_) {
            hover_ = over;
            InvalidateRect(window_, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONUP: {
        const int button = button_at(lparam);
        if (button == 0) return 0;
        DestroyWindow(window_);
        if (button == 1 && callbacks_.settings) callbacks_.settings();
        return 0;
    }
    case WM_KEYDOWN:
        if (wparam == VK_ESCAPE || wparam == VK_RETURN) DestroyWindow(window_);
        return 0;
    case WM_DPICHANGED: {
        dpi_ = HIWORD(wparam);
        const auto* suggested = reinterpret_cast<const RECT*>(lparam);
        SetWindowPos(window_, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                     suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(window_, kFrameTimer);
        window_ = nullptr;
        canvas_.release();
        if (callbacks_.closed) callbacks_.closed();
        return 0;
    default:
        return DefWindowProcW(window_, message, wparam, lparam);
    }
}

}  // namespace monilux
