#include "ui/flyout.h"

#include <windowsx.h>
#include <dwmapi.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

#include "platform/system.h"


namespace monilux {
namespace {

constexpr wchar_t kClass[] = L"Monilux.Flyout";
constexpr UINT_PTR kFrameTimer = 1;
constexpr UINT_PTR kStatusTimer = 2;
constexpr UINT kFrameMs = 10;
constexpr std::uint32_t kValueMs = 260;
constexpr std::uint32_t kHoverMs = 120;
constexpr std::uint32_t kOpenMs = 220;
constexpr std::uint32_t kCloseMs = 110;
constexpr std::uint32_t kTurnMs = 600;
constexpr std::uint32_t kMinBusyMs = kTurnMs;      // one whole turn
constexpr std::uint32_t kDoneMs = 1200;
constexpr int kWheelStep = 5;
constexpr int kSlide = 18;  // distance of the open and close motion
constexpr wchar_t kLinkGlyph[] = L"\uE71B";
constexpr wchar_t kRefreshGlyph[] = L"\uE72C";
constexpr wchar_t kSettingsGlyph[] = L"\uE713";

D2D1_RECT_F to_d2d(const Rect& r) {
    return D2D1::RectF(static_cast<float>(r.left), static_cast<float>(r.top), static_cast<float>(r.right),
                       static_cast<float>(r.bottom));
}

}  // namespace

bool Flyout::create() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{sizeof(window_class)};
    window_class.lpfnWndProc = proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = kClass;
    RegisterClassExW(&window_class);  // fails harmlessly when already registered

    if (!canvas_.create()) return false;
    strings_ = callbacks_.text();

    CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClass, L"Monilux", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                    instance, this);
    if (!window_) return false;

    animations_ = animations_enabled();
    light_ = apps_are_light();
    backdrop_ = style_window(window_, light_, DWMSBT_TRANSIENTWINDOW);
    return true;
}

void Flyout::show(const std::vector<FlyoutRow>& rows, bool linked, POINT anchor) {
    if (closing_) destroy();
    anchor_ = anchor;
    const bool opening = !window_;
    if (opening && !create()) {
        destroy();
        return;
    }
    update(rows, linked);
    if (opening) {
        const auto now = GetTickCount64();
        slide_.set(animations_ ? 1.0f : 0.0f);
        slide_.aim(0, now, ms(kOpenMs));
        place();
        ShowWindow(window_, SW_SHOW);
        SetForegroundWindow(window_);
        animate();
    }
}

void Flyout::update(const std::vector<FlyoutRow>& rows, bool linked) {
    if (!window_) return;
    const auto now = GetTickCount64();
    const int chips_before = chips();
    strings_ = callbacks_.text();
    const bool relayout = rows.size() != rows_.size() || linked != linked_ || chips() != chips_before;
    if (relayout) {
        const bool first = rows_.empty();
        // Switching between linked and per monitor glides from the old average.
        float average = 0;
        for (const Row& row : rows_) average += row.shown.at(now) / static_cast<float>(rows_.size());
        rows_.assign(rows.size(), Row{});
        for (std::size_t i = 0; i < rows.size(); ++i) rows_[i].shown.set(first ? static_cast<float>(rows[i].percent) : average);
        const auto height = static_cast<float>(full_height());
        if (first) height_.set(height);
        else height_.aim(height, now, ms(kValueMs));
        hovered_ = pressed_ = dragging_ = -1;
        if (focus_ >= static_cast<int>(rows.size()) + buttons()) focus_ = 0;
    }
    linked_ = linked;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        rows_[i].label = rows[i].label;
        // The row being dragged follows the pointer, not older readings.
        if (static_cast<int>(i) != dragging_) set_percent(static_cast<int>(i), rows[i].percent, ms(kValueMs));
    }
    place();
    animate();
}

void Flyout::set_busy(bool busy) {
    if (!window_ || busy == busy_) return;
    busy_ = busy;
    const auto now = GetTickCount64();
    if (busy) {
        busy_since_ = now;
        done_until_ = 0;
    } else {
        done_until_ = std::max<std::uint64_t>(now, busy_since_ + kMinBusyMs) + kDoneMs;
        SetTimer(window_, kStatusTimer, static_cast<UINT>(done_until_ - now), nullptr);
    }
    animate();
}

void Flyout::set_percent(int row, int percent, std::uint32_t duration) {
    rows_[row].percent = percent;
    if (duration) rows_[row].shown.aim(static_cast<float>(percent), GetTickCount64(), duration);
    else rows_[row].shown.set(static_cast<float>(percent));
}

void Flyout::place() {
    const HMONITOR monitor = MonitorFromPoint(anchor_, MONITOR_DEFAULTTONEAREST);
    UINT x = 96, y = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &x, &y);
    dpi_ = x;
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);

    const auto now = GetTickCount64();
    const int width = MulDiv(flyout::kWidth, dpi_, 96);
    const int height = MulDiv(static_cast<int>(std::lround(height_.at(now))), dpi_, 96);
    const int gap = MulDiv(12, dpi_, 96);
    const RECT& work = info.rcWork;
    const int left = std::clamp<int>(anchor_.x - width / 2, work.left + gap, std::max<int>(work.left + gap, work.right - width - gap));
    below_ = anchor_.y > (work.top + work.bottom) / 2;
    const int top = below_ ? work.bottom - height - gap : work.top + gap;
    home_ = {left, top, left + width, top + height};
    const int offset = static_cast<int>(std::lround(slide_.at(now) * MulDiv(kSlide, dpi_, 96)));
    SetWindowPos(window_, HWND_TOPMOST, left, top + (below_ ? offset : -offset), width, height, SWP_NOACTIVATE);
}

bool Flyout::moving(std::uint64_t now) const {
    if (!slide_.done(now) || !height_.done(now)) return true;
    if ((busy_ && animations_) || (done_until_ && now < busy_since_ + kMinBusyMs)) return true;
    for (const Row& row : rows_) {
        if (!row.shown.done(now) || !row.hover.done(now)) return true;
    }
    for (const Tween& tween : button_hover_) {
        if (!tween.done(now)) return true;
    }
    return false;
}

void Flyout::animate() {
    if (!window_) return;
    InvalidateRect(window_, nullptr, FALSE);
    UpdateWindow(window_);
    if (moving(GetTickCount64())) SetTimer(window_, kFrameTimer, kFrameMs, nullptr);
}

void Flyout::theme_changed() {
    if (!window_) return;
    light_ = apps_are_light();
    backdrop_ = style_window(window_, light_, DWMSBT_TRANSIENTWINDOW);
    InvalidateRect(window_, nullptr, FALSE);
}

void Flyout::close() {
    if (!window_ || closing_) return;
    closing_ = true;
    if (GetCapture() == window_) ReleaseCapture();
    if (callbacks_.closed) callbacks_.closed();
    if (!animations_) {
        destroy();
        return;
    }
    slide_.aim(1, GetTickCount64(), kCloseMs);
    animate();
}

void Flyout::destroy() {
    if (window_) {
        const HWND window = window_;
        window_ = nullptr;
        DestroyWindow(window);
    }
    rows_.clear();
    canvas_.release();
    for (Tween& tween : button_hover_) tween.set(0);
    hovered_ = pressed_ = dragging_ = focus_ = -1;
    busy_ = closing_ = tracking_ = false;
    done_until_ = 0;
    wheel_rest_ = 0;
}

void Flyout::paint() {
    canvas_.paint(window_, dpi_, static_cast<float>(flyout::kWidth), strings_.rtl, [this] { draw(); });
}

void Flyout::draw() {
    canvas_.clear(palette(light_, backdrop_).background);
    const auto now = GetTickCount64();
    for (int i = 0; i < rows(); ++i) draw_row(i, now);
    draw_footer(now);
}

void Flyout::draw_row(int index, std::uint64_t now) {
    const Palette colors = palette(light_, backdrop_);
    const Row& row = rows_[index];
    const float shown = row.shown.at(now);
    const float level = std::clamp(shown / 100.0f, 0.0f, 1.0f);
    const float hover = row.hover.at(now);
    const Rect bounds = row_rect(index);
    const float text_top = static_cast<float>(bounds.top + 6), text_bottom = static_cast<float>(bounds.top + 28);

    // A small sun whose rays grow with the brightness.
    const D2D1_POINT_2F sun{flyout::kPadding + 9.0f, (text_top + text_bottom) / 2};
    const auto sun_color = mix(colors.secondary, colors.sun, level);
    canvas_.circle(sun, 2.5f + 1.5f * level, sun_color);
    for (int ray = 0; ray < 8; ++ray) {
        const float angle = ray * 0.7853982f;
        const float from = 5.5f + level, to = from + 0.5f + 2.5f * level;
        canvas_.line({sun.x + from * std::cos(angle), sun.y + from * std::sin(angle)},
                     {sun.x + to * std::cos(angle), sun.y + to * std::sin(angle)}, sun_color, 1.5f);
    }

    const float right = static_cast<float>(flyout::kWidth - flyout::kPadding);
    canvas_.text(row.label, D2D1::RectF(flyout::kPadding + 26.0f, text_top, right - 52, text_bottom), Canvas::Font::text, colors.text);
    canvas_.text(std::to_wstring(std::lround(shown)) + L"%", D2D1::RectF(right - 52, text_top, right, text_bottom),
                 Canvas::Font::strong, colors.secondary, Canvas::Align::trailing);  // counts with the slider

    const Rect area = slider_rect(index);
    const float middle = (area.top + area.bottom) / 2.0f;
    const float from = static_cast<float>(thumb_x(0)), to = static_cast<float>(thumb_x(100));
    const float at = from + (to - from) * level;
    const float thickness = 6.0f + hover;
    canvas_.line({from, middle}, {to, middle}, colors.track, thickness);
    // The filled part runs from violet to orange and warms up as the level rises.
    const auto end = mix(colors.low, colors.high, level);
    canvas_.gradient({from, middle}, {at, middle}, colors.low, end, thickness);

    const float radius = static_cast<float>(flyout::kThumbRadius);
    auto glow = end;
    glow.a = 0.14f + 0.18f * hover;
    canvas_.circle({at, middle}, radius + 2.0f + 3.0f * level + 3.0f * hover, glow);
    canvas_.circle({at, middle}, radius + hover, colors.thumb);
    canvas_.circle({at, middle}, radius * 0.45f + (dragging_ == index ? 1.5f : 0.0f), end);
    if (focus_ == index) canvas_.outline(to_d2d(area), 8, colors.text);
}

void Flyout::draw_footer(std::uint64_t now) {
    const Palette colors = palette(light_, backdrop_);
    // The footer follows the animated height, so it never jumps.
    const int lift = full_height() - static_cast<int>(std::lround(height_.at(now)));
    const auto button_rect = [&](int i) {
        Rect r = button_bounds(i);
        r.top -= lift;
        r.bottom -= lift;
        return r;
    };

    // Says what the pointed button does, or what is happening.
    const int button = hovered_ >= rows() ? hovered_ - rows() : focus_ >= rows() ? focus_ - rows() : -1;
    std::wstring hint;
    // A refresh and its result come before the description of the pointed button.
    if (busy_ || (done_until_ && now < busy_since_ + kMinBusyMs)) hint = strings_.refreshing;
    else if (done_until_ && now < done_until_) hint = strings_.up_to_date;
    else if (button == 0) hint = strings_.settings;
    else if (button == 1) hint = linked_ ? strings_.each_monitor : strings_.one_slider;
    else if (button == 2) hint = strings_.read_again;
    else if (button == 3) hint = strings_.theme;
    if (!hint.empty()) {
        const Rect leftmost = button_rect(3);
        canvas_.text(hint, D2D1::RectF(static_cast<float>(flyout::kPadding), static_cast<float>(leftmost.top),
                                       static_cast<float>(leftmost.left - 8), static_cast<float>(leftmost.bottom)),
                     Canvas::Font::caption, colors.secondary);
    }

    // Buttons from the end of the row: settings, link, refresh, theme (drawn, no glyph).
    const wchar_t* const glyphs[] = {kSettingsGlyph, kLinkGlyph, kRefreshGlyph};
    for (int i = 0; i < chips(); ++i) {
        const Rect r = button_rect(4 + i);
        const float hover = button_hover_[4 + i].at(now);
        const float shrink = pressed_ == rows() + 4 + i ? 2.0f : 0.0f;
        const auto shape = D2D1::RectF(r.left + shrink, r.top + shrink, r.right - shrink, r.bottom - shrink);
        auto back = colors.hover;
        back.a *= 1.0f + 1.4f * hover;
        canvas_.fill(shape, 8, back);
        canvas_.text(strings_.profiles[i], to_d2d(r), Canvas::Font::text, colors.text, Canvas::Align::center);
        if (focus_ == rows() + 4 + i) canvas_.outline(shape, 8, colors.text);
    }
    for (int i = 0; i < 4; ++i) {
        const Rect r = button_rect(i);
        const float hover = button_hover_[i].at(now);
        const bool active = i == 1 && linked_;
        const float shrink = pressed_ == rows() + i ? 2.0f : 0.0f;
        const auto shape = D2D1::RectF(r.left + shrink, r.top + shrink, r.right - shrink, r.bottom - shrink);
        auto back = colors.hover;
        back.a *= 1.0f + 1.4f * hover;
        canvas_.fill(shape, 8, active ? mix(colors.high, colors.sun, hover) : back);

        const bool turning = i == 2 && animations_ && (busy_ || (done_until_ && now < busy_since_ + kMinBusyMs));
        const float angle = turning ? static_cast<float>((now - busy_since_) % kTurnMs) * 360.0f / kTurnMs : 0.0f;
        const D2D1_POINT_2F centre{(r.left + r.right) / 2.0f, (r.top + r.bottom) / 2.0f};
        if (i == 3) {
            constexpr float radius = 7.5f;
            const auto box = D2D1::RectF(centre.x - radius, centre.y - radius, centre.x + radius, centre.y + radius);
            canvas_.clip(D2D1::RectF(centre.x, box.top - 1, box.right + 1, box.bottom + 1));
            canvas_.circle(centre, radius, colors.text);
            canvas_.unclip();
            canvas_.outline(box, radius, colors.text, 1.4f);
        } else {
            canvas_.turned_text(glyphs[i], to_d2d(r), Canvas::Font::icon, active ? D2D1::ColorF(0x1B1B1F) : colors.text, centre, angle);
        }
        if (focus_ == rows() + i) canvas_.outline(shape, 8, colors.text);
    }
}

Rect Flyout::button_bounds(int button) const {
    return button < 4 ? footer_button_rect(rows(), button) : profile_rect(rows(), chips(), button - 4);
}

POINT Flyout::to_dips(LPARAM lparam) const {
    const int x = MulDiv(GET_X_LPARAM(lparam), 96, dpi_);
    return {strings_.rtl ? flyout::kWidth - x : x, MulDiv(GET_Y_LPARAM(lparam), 96, dpi_)};
}

int Flyout::control_at(POINT p) const {
    for (int i = 0; i < buttons(); ++i) {
        if (button_bounds(i).contains(p.x, p.y)) return rows() + i;
    }
    for (int i = 0; i < rows(); ++i) {
        if (slider_rect(i).contains(p.x, p.y)) return i;
    }
    return -1;
}

void Flyout::hover(int control) {
    if (control == hovered_) return;
    const auto now = GetTickCount64();
    const auto aim = [&](int which, float value) {
        if (which >= 0 && which < rows()) rows_[which].hover.aim(value, now, ms(kHoverMs));
        else if (which >= rows()) button_hover_[which - rows()].aim(value, now, ms(kHoverMs));
    };
    aim(hovered_, 0);
    hovered_ = control;
    aim(hovered_, 1);
    animate();
}

void Flyout::move_slider(int row, int percent, std::uint32_t duration) {
    percent = std::clamp(percent, 0, 100);
    if (row < 0 || row >= rows() || rows_[row].percent == percent) return;
    set_percent(row, percent, duration);
    animate();
    if (callbacks_.level) callbacks_.level(row, percent);
}

void Flyout::press(int button) {
    if (button == 0 && callbacks_.settings) callbacks_.settings();
    if (button == 1 && callbacks_.link) callbacks_.link();
    if (button == 2 && callbacks_.refresh) callbacks_.refresh();
    if (button == 3 && callbacks_.theme) callbacks_.theme();
    if (button >= 4 && callbacks_.profile) callbacks_.profile(button - 4);
}

LRESULT CALLBACK Flyout::proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        auto* self = static_cast<Flyout*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<Flyout*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    // window_ is cleared before destruction starts, so late messages get the default.
    return self && self->window_ == window ? self->handle(message, wparam, lparam)
                                           : DefWindowProcW(window, message, wparam, lparam);
}

LRESULT Flyout::handle(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_PAINT:
        paint();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_NCCALCSIZE:
        return 0;
    case WM_TIMER: {
        const auto now = GetTickCount64();
        if (wparam == kStatusTimer) {
            KillTimer(window_, kStatusTimer);
            done_until_ = 0;
            InvalidateRect(window_, nullptr, FALSE);
            return 0;
        }
        if (closing_ && slide_.done(now)) {
            destroy();
            return 0;
        }
        if (!slide_.done(now) || !height_.done(now)) place();
        else if (RECT at{}; GetWindowRect(window_, &at) && !EqualRect(&at, &home_) && !closing_) place();
        InvalidateRect(window_, nullptr, FALSE);
        if (!moving(now)) KillTimer(window_, kFrameTimer);  // one last frame, then silence
        return 0;
    }
    case WM_ACTIVATE:
        // Destroying a window inside its own activation change is unsafe: close afterwards.
        if (LOWORD(wparam) == WA_INACTIVE) PostMessageW(window_, WM_CLOSE, 0, 0);
        return 0;
    case WM_CLOSE:
        close();
        return 0;
    case WM_LBUTTONDOWN: {
        if (closing_) return 0;
        const POINT p = to_dips(lparam);
        pressed_ = control_at(p);
        if (pressed_ >= 0 && pressed_ < rows()) {
            dragging_ = pressed_;
            SetCapture(window_);
            move_slider(dragging_, percent_at(p.x), ms(kHoverMs));  // glide to a clicked position
        }
        animate();
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (closing_) return 0;
        const POINT p = to_dips(lparam);
        if (!tracking_) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
            tracking_ = TrackMouseEvent(&track) != FALSE;
        }
        if (dragging_ >= 0) move_slider(dragging_, percent_at(p.x), 0);  // stays under the pointer
        else hover(control_at(p));
        return 0;
    }
    case WM_MOUSELEAVE:
        tracking_ = false;
        if (dragging_ < 0) hover(-1);
        return 0;
    case WM_LBUTTONUP: {
        const int pressed = pressed_;
        pressed_ = -1;
        if (dragging_ >= 0) ReleaseCapture();
        else if (pressed >= rows() && !closing_ && control_at(to_dips(lparam)) == pressed) press(pressed - rows());
        animate();
        return 0;
    }
    case WM_CAPTURECHANGED:
        dragging_ = -1;
        return 0;
    case WM_MOUSEWHEEL: {
        POINT p{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
        ScreenToClient(window_, &p);
        const int row = row_at(rows(), MulDiv(p.y, 96, dpi_));
        wheel_rest_ += GET_WHEEL_DELTA_WPARAM(wparam);  // precision wheels send fractions of a notch
        const int notches = wheel_rest_ / WHEEL_DELTA;
        wheel_rest_ -= notches * WHEEL_DELTA;
        if (row >= 0 && notches && !closing_) move_slider(row, rows_[row].percent + notches * kWheelStep, ms(kHoverMs));
        return 0;
    }
    case WM_KEYDOWN: {
        if (closing_) return 0;
        const int count = rows() + buttons();
        const int key = static_cast<int>(wparam);
        if (key == VK_ESCAPE) {
            close();
            return 0;
        }
        if (key == VK_TAB || key == VK_UP || key == VK_DOWN) {
            const bool back = key == VK_UP || (key == VK_TAB && GetKeyState(VK_SHIFT) < 0);
            focus_ = focus_ < 0 ? 0 : (focus_ + (back ? count - 1 : 1)) % count;
        } else if (focus_ >= 0 && focus_ < rows()) {
            const int now = rows_[focus_].percent;
            const int target = key == VK_LEFT ? now - 1 : key == VK_RIGHT ? now + 1 : key == VK_PRIOR ? now + 10
                             : key == VK_NEXT ? now - 10 : key == VK_HOME ? 0 : key == VK_END ? 100 : now;
            move_slider(focus_, target, ms(kHoverMs));
        } else if (focus_ >= rows() && (key == VK_RETURN || key == VK_SPACE)) {
            press(focus_ - rows());
        }
        animate();
        return 0;
    }
    default:
        return DefWindowProcW(window_, message, wparam, lparam);
    }
}

}  // namespace monilux
