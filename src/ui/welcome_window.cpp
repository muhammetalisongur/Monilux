#include "ui/welcome_window.h"

#include <shellscalingapi.h>
#include <windowsx.h>

#include <algorithm>

#include "core/welcome_scene.h"
#include "platform/system.h"
#include "../../res/resource.h"

namespace monilux {
namespace {

constexpr wchar_t kClass[] = L"Monilux.Welcome";
constexpr UINT_PTR kFrameTimer = 1;
constexpr float kWidth = 420, kHeight = 460;
constexpr float kSceneTop = 122;
constexpr D2D1_RECT_F kSettingsButton{24, 408, 206, 440}, kDoneButton{214, 408, 396, 440};
constexpr std::uint32_t kStillFrame = 2700;  // without animations: the icon on its way down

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
    canvas_.clear(colors.background);
    canvas_.text(text_.title, rect(24, 14, kWidth - 24, 48), Canvas::Font::title, colors.text, Canvas::Align::center);
    canvas_.text(text_.text, rect(30, 54, kWidth - 30, 114), Canvas::Font::text, colors.secondary, Canvas::Align::center, true);
    draw_scene({24, kSceneTop});
    canvas_.text(text_.hint, rect(30, kSceneTop + kSceneHeight + 16, kWidth - 30, 398), Canvas::Font::caption, colors.secondary,
                 Canvas::Align::center, true);
    const auto button = [&](const D2D1_RECT_F& r, const std::wstring& label, bool primary, bool hot) {
        auto fill = primary ? (hot ? colors.sun : colors.high) : colors.hover;
        if (!primary && hot) fill.a *= 2;
        canvas_.fill(r, 6, fill);
        canvas_.text(label, r, Canvas::Font::text, primary ? D2D1::ColorF(0x1B1B1F) : colors.text, Canvas::Align::center);
    };
    button(kSettingsButton, text_.settings, false, hover_ == 1);
    button(kDoneButton, text_.done, true, hover_ == 2);
}

// Our icon: a small sun on the two colours of the levels.
void WelcomeWindow::draw_app_icon(D2D1_POINT_2F centre, float size) {
    const Palette colors = palette(light_, backdrop_);
    const float half = size / 2;
    canvas_.fill(rect(centre.x - half, centre.y - half, centre.x + half, centre.y + half), size * 0.28f, colors.low);
    canvas_.circle({centre.x, centre.y - size * 0.08f}, size * 0.22f, colors.high);
    canvas_.line({centre.x - size * 0.28f, centre.y + size * 0.27f}, {centre.x + size * 0.28f, centre.y + size * 0.27f},
                 colors.thumb, size * 0.1f);
}

// Laid out left to right in every language: it is a picture of the taskbar.
void WelcomeWindow::draw_scene(D2D1_POINT_2F origin) {
    const Palette colors = palette(light_, backdrop_);
    const auto elapsed = animations_ ? static_cast<std::uint32_t>(GetTickCount64() - opened_) : kStillFrame;
    const SceneFrame frame = welcome_scene(elapsed);
    const auto at = [&](float x, float y) { return D2D1::Point2F(origin.x + x, origin.y + y); };
    const auto box = [&](float l, float t, float r, float b) {
        return rect(origin.x + l, origin.y + t, origin.x + r, origin.y + b);
    };

    // The desktop, then the taskbar along its bottom.
    canvas_.fill(box(0, 0, kSceneWidth, kSceneHeight), 10, light_ ? D2D1::ColorF(0xDDE3F0) : D2D1::ColorF(0x2B2F45));
    canvas_.fill(box(0, 166, kSceneWidth, kSceneHeight), 8, light_ ? D2D1::ColorF(0xF7F7F9) : D2D1::ColorF(0x17171B));
    const auto ink = light_ ? D2D1::ColorF(0x1B1B1F) : D2D1::ColorF(0xFFFFFF);
    auto soft = ink;
    soft.a = 0.25f;
    for (int i = 0; i < 3; ++i) canvas_.fill(box(16 + i * 30.0f, 178, 36 + i * 30.0f, 198), 5, soft);
    // ^ , network, volume, clock
    canvas_.line(at(kSceneArrow.x - 6, kSceneArrow.y + 3), at(kSceneArrow.x, kSceneArrow.y - 3), ink, 1.8f);
    canvas_.line(at(kSceneArrow.x, kSceneArrow.y - 3), at(kSceneArrow.x + 6, kSceneArrow.y + 3), ink, 1.8f);
    for (const float x : {262.0f, 286.0f}) canvas_.circle(at(x, 188), 6, soft);
    canvas_.fill(box(310, 180, 354, 186), 3, soft);
    canvas_.fill(box(318, 191, 354, 196), 2.5f, soft);
    // Where the icon goes.
    if (frame.dragging) canvas_.outline(box(kSceneOnTaskbar.x - 13, 175, kSceneOnTaskbar.x + 13, 201), 6, colors.high, 1.5f);

    if (frame.flyout > 0) {
        const float lift = (1 - frame.flyout) * 10;
        canvas_.fade(frame.flyout);
        canvas_.fill(box(150, 74 + lift, 246, 156 + lift), 8, light_ ? D2D1::ColorF(0xFFFFFF) : D2D1::ColorF(0x202027));
        for (const auto& [x, y] : {std::pair{174.0f, 98.0f}, {198.0f, 98.0f}, {222.0f, 98.0f}, {174.0f, 126.0f}, {198.0f, 126.0f}}) {
            canvas_.fill(box(x - 8, y - 8 + lift, x + 8, y + 8 + lift), 4, soft);
        }
        canvas_.fade(1);
    }

    if (frame.landed > 0) {
        auto glow = colors.high;
        glow.a = 0.35f * frame.landed;
        canvas_.circle(at(frame.icon.x, frame.icon.y), 13 + 6 * frame.landed, glow);
    }
    // Hidden with the closed flyout, unless it has been taken out of it.
    const float seen = frame.moved || frame.dragging ? 1.0f : frame.flyout;
    if (seen > 0) {
        canvas_.fade(seen);
        draw_app_icon(at(frame.icon.x, frame.icon.y), frame.dragging ? 22.0f : 18.0f);
        canvas_.fade(1);
    }

    // The pointer, with a ring while its button is down.
    const D2D1_POINT_2F tip = at(frame.pointer.x, frame.pointer.y);
    if (frame.pressed > 0) {
        auto ring = colors.high;
        ring.a = 0.5f;
        canvas_.circle(tip, 9, ring);
    }
    const D2D1_POINT_2F arrow[] = {tip, {tip.x, tip.y + 19}, {tip.x + 5, tip.y + 14}, {tip.x + 8.5f, tip.y + 21},
                                   {tip.x + 12, tip.y + 19.5f}, {tip.x + 8.5f, tip.y + 13}, {tip.x + 14, tip.y + 13}};
    canvas_.polygon(arrow, static_cast<int>(std::size(arrow)), D2D1::ColorF(0xFFFFFF), D2D1::ColorF(0x111114));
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
