#include "ui/flyout.h"

#include <windowsx.h>
#include <dwmapi.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

#include "platform/system.h"

using Microsoft::WRL::ComPtr;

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
constexpr std::uint32_t kMinBusyMs = 2 * kTurnMs;  // long enough to read, whole turns
constexpr std::uint32_t kDoneMs = 2000;
constexpr int kWheelStep = 5;
constexpr int kSlide = 18;  // distance of the open and close motion
constexpr wchar_t kLinkGlyph[] = L"\uE71B";
constexpr wchar_t kRefreshGlyph[] = L"\uE72C";

struct Palette {
    D2D1_COLOR_F background, text, secondary, track, hover, thumb, low, high, sun;
};

Palette palette(bool light, bool backdrop) {
    const float alpha = backdrop ? 0.60f : 1.0f;  // let the acrylic show through
    if (light) {
        return {D2D1::ColorF(0xF5F5F7, alpha), D2D1::ColorF(0x1B1B1F), D2D1::ColorF(0x5F5F66),
                D2D1::ColorF(0x000000, 0.14f), D2D1::ColorF(0x000000, 0.06f), D2D1::ColorF(0xFFFFFF),
                D2D1::ColorF(0x6D28D9), D2D1::ColorF(0xF97316), D2D1::ColorF(0xD97706)};
    }
    return {D2D1::ColorF(0x1F1F24, alpha), D2D1::ColorF(0xFFFFFF), D2D1::ColorF(0xB9B9C2),
            D2D1::ColorF(0xFFFFFF, 0.14f), D2D1::ColorF(0xFFFFFF, 0.08f), D2D1::ColorF(0xFFFFFF),
            D2D1::ColorF(0x8B5CF6), D2D1::ColorF(0xFB923C), D2D1::ColorF(0xFFD166)};
}

D2D1_COLOR_F mix(const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float t) {
    return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}

D2D1_RECT_F to_d2d(const Rect& r) {
    return D2D1::RectF(static_cast<float>(r.left), static_cast<float>(r.top), static_cast<float>(r.right),
                       static_cast<float>(r.bottom));
}

bool transparency_enabled() {
    DWORD value = 1, size = sizeof(value);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"EnableTransparency", RRF_RT_REG_DWORD, nullptr, &value, &size);
    return value != 0;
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

    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf())) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(write_.GetAddressOf())))) {
        return false;
    }
    // Software rendering keeps the graphics driver out of the process.
    const auto properties = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    const auto stroke = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND);
    if (FAILED(factory_->CreateDCRenderTarget(&properties, &target_)) ||
        FAILED(factory_->CreateStrokeStyle(stroke, nullptr, 0, &round_))) {
        return false;
    }

    const auto format = [this](const wchar_t* family, float size, DWRITE_FONT_WEIGHT weight, ComPtr<IDWriteTextFormat>& out) {
        return SUCCEEDED(write_->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                                  DWRITE_FONT_STRETCH_NORMAL, size, L"", &out));
    };
    // Segoe Fluent Icons comes with Windows 11; Windows 10 has Segoe MDL2 Assets.
    ComPtr<IDWriteFontCollection> fonts;
    UINT32 index = 0;
    BOOL fluent = FALSE;
    if (SUCCEEDED(write_->GetSystemFontCollection(&fonts))) fonts->FindFamilyName(L"Segoe Fluent Icons", &index, &fluent);
    if (!format(L"Segoe UI", 14.0f, DWRITE_FONT_WEIGHT_NORMAL, text_) ||
        !format(L"Segoe UI", 14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, value_) ||
        !format(L"Segoe UI", 12.0f, DWRITE_FONT_WEIGHT_NORMAL, small_) ||
        !format(fluent ? L"Segoe Fluent Icons" : L"Segoe MDL2 Assets", 16.0f, DWRITE_FONT_WEIGHT_NORMAL, glyph_)) {
        return false;
    }
    value_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    glyph_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    glyph_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    small_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    text_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClass, L"Monilux", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                    instance, this);
    if (!window_) return false;

    BOOL animations = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
    animations_ = animations != FALSE;

    light_ = apps_are_light();
    const BOOL dark = !light_;
    DwmSetWindowAttribute(window_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    const DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
    DwmSetWindowAttribute(window_, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
    const DWM_SYSTEMBACKDROP_TYPE type = DWMSBT_TRANSIENTWINDOW;
    backdrop_ = transparency_enabled() &&
                SUCCEEDED(DwmSetWindowAttribute(window_, DWMWA_SYSTEMBACKDROP_TYPE, &type, sizeof(type)));
    if (backdrop_) {
        const MARGINS whole{-1, -1, -1, -1};
        DwmExtendFrameIntoClientArea(window_, &whole);
    }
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
    const bool relayout = rows.size() != rows_.size() || linked != linked_;
    if (relayout) {
        const bool first = rows_.empty();
        // Switching between linked and per monitor glides from the old average.
        float average = 0;
        for (const Row& row : rows_) average += row.shown.at(now) / static_cast<float>(rows_.size());
        rows_.assign(rows.size(), Row{});
        for (std::size_t i = 0; i < rows.size(); ++i) rows_[i].shown.set(first ? static_cast<float>(rows[i].percent) : average);
        const auto height = static_cast<float>(flyout_height(static_cast<int>(rows.size())));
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
    return !button_hover_[0].done(now) || !button_hover_[1].done(now);
}

void Flyout::animate() {
    if (!window_) return;
    InvalidateRect(window_, nullptr, FALSE);
    UpdateWindow(window_);
    if (moving(GetTickCount64())) SetTimer(window_, kFrameTimer, kFrameMs, nullptr);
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
    target_.Reset();
    round_.Reset();
    text_.Reset();
    value_.Reset();
    small_.Reset();
    glyph_.Reset();
    write_.Reset();
    factory_.Reset();
    for (Tween& tween : button_hover_) tween.set(0);
    hovered_ = pressed_ = dragging_ = focus_ = -1;
    busy_ = closing_ = tracking_ = false;
    done_until_ = 0;
    wheel_rest_ = 0;
}

void Flyout::paint() {
    PAINTSTRUCT paint_struct;
    const HDC screen = BeginPaint(window_, &paint_struct);
    RECT client;
    GetClientRect(window_, &client);

    // Draw into a 32 bit bitmap: its alpha channel is what lets the backdrop through.
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(info.bmiHeader), client.right, -client.bottom, 1, 32, BI_RGB};
    void* bits = nullptr;
    const HDC memory = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (memory && bitmap) {
        const HGDIOBJ previous = SelectObject(memory, bitmap);
        if (SUCCEEDED(target_->BindDC(memory, &client))) {
            target_->SetDpi(static_cast<float>(dpi_), static_cast<float>(dpi_));
            target_->BeginDraw();
            draw(target_.Get());
            target_->EndDraw();
        }
        BitBlt(screen, 0, 0, client.right, client.bottom, memory, 0, 0, SRCCOPY);
        SelectObject(memory, previous);
    }
    if (bitmap) DeleteObject(bitmap);
    if (memory) DeleteDC(memory);
    EndPaint(window_, &paint_struct);
}

void Flyout::draw(ID2D1RenderTarget* target) {
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target->Clear(palette(light_, backdrop_).background);
    const auto now = GetTickCount64();
    for (int i = 0; i < rows(); ++i) draw_row(target, i, now);
    draw_footer(target, now);
}

void Flyout::draw_row(ID2D1RenderTarget* target, int index, std::uint64_t now) {
    const Palette colors = palette(light_, backdrop_);
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(target->CreateSolidColorBrush(colors.text, &brush))) return;
    const auto use = [&brush](const D2D1_COLOR_F& color) {
        brush->SetColor(color);
        return brush.Get();
    };

    const Row& row = rows_[index];
    const float shown = row.shown.at(now);
    const float level = std::clamp(shown / 100.0f, 0.0f, 1.0f);
    const float hover = row.hover.at(now);
    const Rect bounds = row_rect(index);
    const float text_top = static_cast<float>(bounds.top + 6), text_bottom = static_cast<float>(bounds.top + 28);

    // A small sun whose rays grow with the brightness.
    const D2D1_POINT_2F sun{flyout::kPadding + 9.0f, (text_top + text_bottom) / 2};
    const auto sun_color = mix(colors.secondary, colors.sun, level);
    target->FillEllipse(D2D1::Ellipse(sun, 2.5f + 1.5f * level, 2.5f + 1.5f * level), use(sun_color));
    for (int ray = 0; ray < 8; ++ray) {
        const float angle = ray * 0.7853982f;
        const float from = 5.5f + level, to = from + 0.5f + 2.5f * level;
        target->DrawLine({sun.x + from * std::cos(angle), sun.y + from * std::sin(angle)},
                         {sun.x + to * std::cos(angle), sun.y + to * std::sin(angle)}, use(sun_color), 1.5f, round_.Get());
    }

    const auto text_area = D2D1::RectF(flyout::kPadding + 26.0f, text_top,
                                       static_cast<float>(flyout::kWidth - flyout::kPadding - 52), text_bottom);
    target->DrawTextW(row.label.c_str(), static_cast<UINT32>(row.label.size()), text_.Get(), text_area, use(colors.text),
                      D2D1_DRAW_TEXT_OPTIONS_CLIP);
    const std::wstring value = std::to_wstring(std::lround(shown)) + L"%";  // counts with the slider
    const auto value_area = D2D1::RectF(text_area.right, text_top, static_cast<float>(flyout::kWidth - flyout::kPadding), text_bottom);
    target->DrawTextW(value.c_str(), static_cast<UINT32>(value.size()), value_.Get(), value_area, use(colors.secondary));

    const Rect area = slider_rect(index);
    const float middle = (area.top + area.bottom) / 2.0f;
    const float from = static_cast<float>(thumb_x(0)), to = static_cast<float>(thumb_x(100));
    const float at = from + (to - from) * level;
    const float thickness = 6.0f + hover;
    target->DrawLine({from, middle}, {to, middle}, use(colors.track), thickness, round_.Get());

    // The filled part runs from violet to orange and warms up as the level rises.
    const auto end = mix(colors.low, colors.high, level);
    const D2D1_GRADIENT_STOP stops[] = {{0.0f, colors.low}, {1.0f, end}};
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> fill;
    if (SUCCEEDED(target->CreateGradientStopCollection(stops, 2, &collection)) &&
        SUCCEEDED(target->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({from, middle}, {std::max(at, from + 1), middle}), collection.Get(), &fill))) {
        if (at > from) target->DrawLine({from, middle}, {at, middle}, fill.Get(), thickness, round_.Get());
    }

    const float radius = static_cast<float>(flyout::kThumbRadius);
    auto glow = end;
    glow.a = 0.14f + 0.18f * hover;
    const float halo = radius + 2.0f + 3.0f * level + 3.0f * hover;
    target->FillEllipse(D2D1::Ellipse({at, middle}, halo, halo), use(glow));
    target->FillEllipse(D2D1::Ellipse({at, middle}, radius + hover, radius + hover), use(colors.thumb));
    const float core = radius * 0.45f + (dragging_ == index ? 1.5f : 0.0f);
    target->FillEllipse(D2D1::Ellipse({at, middle}, core, core), use(end));
    if (focus_ == index) target->DrawRoundedRectangle(D2D1::RoundedRect(to_d2d(area), 8, 8), use(colors.text), 1.5f);
}

void Flyout::draw_footer(ID2D1RenderTarget* target, std::uint64_t now) {
    const Palette colors = palette(light_, backdrop_);
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(target->CreateSolidColorBrush(colors.text, &brush))) return;
    const auto use = [&brush](const D2D1_COLOR_F& color) {
        brush->SetColor(color);
        return brush.Get();
    };
    // The footer follows the animated height, so it never jumps.
    const int lift = flyout_height(rows()) - static_cast<int>(std::lround(height_.at(now)));
    const auto button_rect = [&](int i) {
        Rect r = footer_button_rect(rows(), i);
        r.top -= lift;
        r.bottom -= lift;
        return r;
    };

    // Says what the pointed button does, or what is happening.
    const int button = hovered_ >= rows() ? hovered_ - rows() : focus_ >= rows() ? focus_ - rows() : -1;
    std::wstring hint;
    // A refresh and its result come before the description of the pointed button.
    if (busy_ || (done_until_ && now < busy_since_ + kMinBusyMs)) hint = L"Refreshing…";
    else if (done_until_ && now < done_until_) hint = L"Up to date ✓";
    else if (button == 0) hint = linked_ ? L"Show each monitor" : L"One slider for all";
    else if (button == 1) hint = L"Read the monitors again";
    if (!hint.empty()) {
        const Rect leftmost = button_rect(buttons() - 1);
        const auto area = D2D1::RectF(static_cast<float>(flyout::kPadding), static_cast<float>(leftmost.top),
                                      static_cast<float>(leftmost.left - 8), static_cast<float>(leftmost.bottom));
        target->DrawTextW(hint.c_str(), static_cast<UINT32>(hint.size()), small_.Get(), area, use(colors.secondary),
                          D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    // Buttons from the right: link, refresh.
    const wchar_t* const glyphs[] = {kLinkGlyph, kRefreshGlyph};
    for (int i = 0; i < buttons(); ++i) {
        const Rect r = button_rect(i);
        const float hover = button_hover_[i].at(now);
        const bool active = i == 0 && linked_;
        const float shrink = pressed_ == rows() + i ? 2.0f : 0.0f;
        const auto shape = D2D1::RoundedRect(
            D2D1::RectF(r.left + shrink, r.top + shrink, r.right - shrink, r.bottom - shrink), 8, 8);
        auto back = colors.hover;
        back.a *= 1.0f + 1.4f * hover;
        target->FillRoundedRectangle(shape, use(active ? mix(colors.high, colors.sun, hover) : back));

        D2D1_MATRIX_3X2_F turn = D2D1::Matrix3x2F::Identity();
        const bool turning = i == 1 && animations_ && (busy_ || (done_until_ && now < busy_since_ + kMinBusyMs));
        if (turning) {
            const float angle = static_cast<float>((now - busy_since_) % kTurnMs) * 360.0f / kTurnMs;
            turn = D2D1::Matrix3x2F::Rotation(angle, {(r.left + r.right) / 2.0f, (r.top + r.bottom) / 2.0f});
        }
        target->SetTransform(turn);
        target->DrawTextW(glyphs[i], 1, glyph_.Get(), to_d2d(r), use(active ? D2D1::ColorF(0x1B1B1F) : colors.text));
        target->SetTransform(D2D1::Matrix3x2F::Identity());
        if (focus_ == rows() + i) target->DrawRoundedRectangle(shape, use(colors.text), 1.5f);
    }
}

POINT Flyout::to_dips(LPARAM lparam) const {
    return {MulDiv(GET_X_LPARAM(lparam), 96, dpi_), MulDiv(GET_Y_LPARAM(lparam), 96, dpi_)};
}

int Flyout::control_at(POINT p) const {
    for (int i = 0; i < buttons(); ++i) {
        if (footer_button_rect(rows(), i).contains(p.x, p.y)) return rows() + i;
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
    if (button == 0 && callbacks_.link) callbacks_.link();
    if (button == 1 && callbacks_.refresh) callbacks_.refresh();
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
