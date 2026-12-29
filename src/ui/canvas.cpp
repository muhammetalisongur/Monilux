#include "ui/canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace monilux {
namespace {

bool registry_flag(const wchar_t* name) {
    DWORD value = 1, size = sizeof(value);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", name,
                 RRF_RT_REG_DWORD, nullptr, &value, &size);
    return value != 0;
}

}  // namespace

Palette palette(bool light, bool backdrop) {
    const float alpha = backdrop ? 0.60f : 1.0f;
    if (light) {
        return {D2D1::ColorF(0xF3F3F6, alpha), D2D1::ColorF(0xFFFFFF, backdrop ? 0.70f : 1.0f), D2D1::ColorF(0x1B1B1F),
                D2D1::ColorF(0x5F5F66), D2D1::ColorF(0x000000, 0.14f), D2D1::ColorF(0x000000, 0.06f),
                D2D1::ColorF(0xFFFFFF), D2D1::ColorF(0x6D28D9), D2D1::ColorF(0xF97316), D2D1::ColorF(0xD97706), D2D1::ColorF(0xC42B1C)};
    }
    return {D2D1::ColorF(0x1F1F24, alpha), D2D1::ColorF(0xFFFFFF, 0.06f), D2D1::ColorF(0xFFFFFF), D2D1::ColorF(0xB9B9C2),
            D2D1::ColorF(0xFFFFFF, 0.14f), D2D1::ColorF(0xFFFFFF, 0.08f), D2D1::ColorF(0xFFFFFF),
            D2D1::ColorF(0x8B5CF6), D2D1::ColorF(0xFB923C), D2D1::ColorF(0xFFD166), D2D1::ColorF(0xFF6B6B)};
}

D2D1_COLOR_F mix(const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float t) {
    return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}

bool animations_enabled() {
    BOOL on = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
    return on != FALSE;
}

bool style_window(HWND window, bool light, DWM_SYSTEMBACKDROP_TYPE type) {
    // A backdrop that is already on keeps its old colours: set it up afresh.
    const DWM_SYSTEMBACKDROP_TYPE off = DWMSBT_NONE;
    DwmSetWindowAttribute(window, DWMWA_SYSTEMBACKDROP_TYPE, &off, sizeof(off));
    const BOOL dark = !light;
    DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    const DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
    DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
    if (!registry_flag(L"EnableTransparency") ||
        FAILED(DwmSetWindowAttribute(window, DWMWA_SYSTEMBACKDROP_TYPE, &type, sizeof(type)))) {
        const DWM_SYSTEMBACKDROP_TYPE none = DWMSBT_NONE;
        DwmSetWindowAttribute(window, DWMWA_SYSTEMBACKDROP_TYPE, &none, sizeof(none));
        const MARGINS flat{0, 0, 0, 0};
        DwmExtendFrameIntoClientArea(window, &flat);
        return false;
    }
    const MARGINS whole{-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(window, &whole);
    return true;
}

bool Canvas::create() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf())) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(write_.GetAddressOf())))) {
        return false;
    }
    const auto properties = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    const auto stroke = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND);
    if (FAILED(factory_->CreateDCRenderTarget(&properties, &target_)) ||
        FAILED(factory_->CreateStrokeStyle(stroke, nullptr, 0, &round_)) ||
        FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(0), &solid_))) {
        return false;
    }
    // Segoe Fluent Icons comes with Windows 11; Windows 10 has Segoe MDL2 Assets.
    ComPtr<IDWriteFontCollection> fonts;
    UINT32 index = 0;
    BOOL fluent = FALSE;
    if (SUCCEEDED(write_->GetSystemFontCollection(&fonts))) fonts->FindFamilyName(L"Segoe Fluent Icons", &index, &fluent);

    const struct { const wchar_t* family; float size; DWRITE_FONT_WEIGHT weight; } wanted[] = {
        {L"Segoe UI", 14, DWRITE_FONT_WEIGHT_NORMAL},
        {L"Segoe UI", 14, DWRITE_FONT_WEIGHT_SEMI_BOLD},
        {L"Segoe UI", 22, DWRITE_FONT_WEIGHT_SEMI_BOLD},
        {L"Segoe UI", 12, DWRITE_FONT_WEIGHT_NORMAL},
        {fluent ? L"Segoe Fluent Icons" : L"Segoe MDL2 Assets", 16, DWRITE_FONT_WEIGHT_NORMAL},
    };
    for (int i = 0; i < 5; ++i) {
        if (FAILED(write_->CreateTextFormat(wanted[i].family, nullptr, wanted[i].weight, DWRITE_FONT_STYLE_NORMAL,
                                            DWRITE_FONT_STRETCH_NORMAL, wanted[i].size, L"", &formats_[i]))) {
            return false;
        }
        // Words that do not fit end in three dots; icons are never cut.
        ComPtr<IDWriteInlineObject> dots;
        if (i < 4 && SUCCEEDED(write_->CreateEllipsisTrimmingSign(formats_[i].Get(), &dots))) {
            const DWRITE_TRIMMING cut{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            formats_[i]->SetTrimming(&cut, dots.Get());
        }
    }
    return true;
}

void Canvas::release() {
    picture_.reset();
    for (auto& format : formats_) format.Reset();
    solid_.Reset();
    round_.Reset();
    target_.Reset();
    write_.Reset();
    factory_.Reset();
    // A window is seldom open: what the heaps keep for the next one goes back to Windows.
    HEAP_OPTIMIZE_RESOURCES_INFORMATION optimize{HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION, 0};
    HeapSetInformation(nullptr, HeapOptimizeResources, &optimize, sizeof(optimize));
}

Canvas::Picture::Picture(HDC screen, SIZE pixels) : size(pixels) {
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(info.bmiHeader), pixels.cx, -pixels.cy, 1, 32, BI_RGB};
    void* bits = nullptr;
    dc = CreateCompatibleDC(screen);
    bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dc && bitmap) previous = SelectObject(dc, bitmap);
}

Canvas::Picture::~Picture() {
    if (previous) SelectObject(dc, previous);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
}

void Canvas::render(const Picture& picture, UINT dpi, float width, bool rtl, const std::function<void()>& draw) {
    const RECT area{0, 0, picture.size.cx, picture.size.cy};
    if (!picture.previous || !target_ || FAILED(target_->BindDC(picture.dc, &area))) return;
    target_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
    rtl_ = rtl;
    opacity_ = 1;
    width_ = width;
    mirror_ = rtl ? D2D1::Matrix3x2F::Scale(-1, 1) * D2D1::Matrix3x2F::Translation(width, 0) : D2D1::Matrix3x2F::Identity();
    for (auto& format : formats_) {
        format->SetReadingDirection(rtl ? DWRITE_READING_DIRECTION_RIGHT_TO_LEFT : DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    }
    target_->BeginDraw();
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target_->SetTransform(mirror_);
    draw();
    target_->EndDraw();
}

void Canvas::paint(HWND window, UINT dpi, float width, bool rtl, const std::function<void()>& draw) {
    PAINTSTRUCT paint_struct;
    const HDC screen = BeginPaint(window, &paint_struct);
    RECT client;
    GetClientRect(window, &client);
    {
        const Picture picture(screen, {client.right, client.bottom});
        render(picture, dpi, width, rtl, draw);
        if (picture.previous) BitBlt(screen, 0, 0, client.right, client.bottom, picture.dc, 0, 0, SRCCOPY);
    }
    EndPaint(window, &paint_struct);
}

void Canvas::take_picture(SIZE pixels, UINT dpi, float width, bool rtl, const std::function<void()>& draw) {
    const HDC screen = GetDC(nullptr);
    picture_ = std::make_unique<Picture>(screen, pixels);
    ReleaseDC(nullptr, screen);
    render(*picture_, dpi, width, rtl, draw);
}

void Canvas::show_picture(HWND window, int shift) {
    PAINTSTRUCT paint_struct;
    const HDC screen = BeginPaint(window, &paint_struct);
    if (picture_ && picture_->previous) BitBlt(screen, 0, 0, picture_->size.cx, picture_->size.cy + shift, picture_->dc, 0, -shift, SRCCOPY);
    EndPaint(window, &paint_struct);
}

ID2D1SolidColorBrush* Canvas::brush(const D2D1_COLOR_F& color) {
    auto faded = color;
    faded.a *= opacity_;
    solid_->SetColor(faded);
    return solid_.Get();
}

void Canvas::clear(const D2D1_COLOR_F& color) { target_->Clear(color); }

void Canvas::fill(const D2D1_RECT_F& rect, float radius, const D2D1_COLOR_F& color) {
    target_->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush(color));
}

void Canvas::shade(const D2D1_RECT_F& rect, float radius, const D2D1_COLOR_F& top, const D2D1_COLOR_F& bottom) {
    auto first = top, last = bottom;
    first.a *= opacity_;
    last.a *= opacity_;
    const D2D1_GRADIENT_STOP stops[] = {{0.0f, first}, {1.0f, last}};
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> fill_brush;
    if (SUCCEEDED(target_->CreateGradientStopCollection(stops, 2, &collection)) &&
        SUCCEEDED(target_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({rect.left, rect.top}, {rect.left, rect.bottom}), collection.Get(), &fill_brush))) {
        target_->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), fill_brush.Get());
    }
}

void Canvas::outline(const D2D1_RECT_F& rect, float radius, const D2D1_COLOR_F& color, float width) {
    target_->DrawRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush(color), width);
}

void Canvas::line(D2D1_POINT_2F from, D2D1_POINT_2F to, const D2D1_COLOR_F& color, float width) {
    target_->DrawLine(from, to, brush(color), width, round_.Get());
}

void Canvas::gradient(D2D1_POINT_2F from, D2D1_POINT_2F to, const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float width) {
    auto from_colour = a, to_colour = b;
    from_colour.a *= opacity_;
    to_colour.a *= opacity_;
    const D2D1_GRADIENT_STOP stops[] = {{0.0f, from_colour}, {1.0f, to_colour}};
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> fill_brush;
    if (std::abs(to.x - from.x) > 0.5f && SUCCEEDED(target_->CreateGradientStopCollection(stops, 2, &collection)) &&
        SUCCEEDED(target_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(from, to), collection.Get(), &fill_brush))) {
        target_->DrawLine(from, to, fill_brush.Get(), width, round_.Get());
    }
}

void Canvas::circle(D2D1_POINT_2F centre, float radius, const D2D1_COLOR_F& color) {
    target_->FillEllipse(D2D1::Ellipse(centre, radius, radius), brush(color));
}

void Canvas::polygon(const D2D1_POINT_2F* points, int count, const D2D1_COLOR_F& fill_color, const D2D1_COLOR_F& edge) {
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (count < 3 || FAILED(factory_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
    sink->BeginFigure(points[0], D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLines(points + 1, static_cast<UINT32>(count - 1));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (FAILED(sink->Close())) return;
    target_->FillGeometry(path.Get(), brush(fill_color));
    target_->DrawGeometry(path.Get(), brush(edge), 1.0f);
}

IDWriteTextFormat* Canvas::format(Font font) const { return formats_[static_cast<int>(font)].Get(); }

ComPtr<IDWriteTextLayout> Canvas::layout(const std::wstring& value, float width, Font font, bool wrap) const {
    ComPtr<IDWriteTextLayout> result;
    if (write_) {
        write_->CreateTextLayout(value.c_str(), static_cast<UINT32>(value.size()), format(font), width, 1000.0f, &result);
    }
    if (result) result->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    return result;
}

void Canvas::text(const std::wstring& value, const D2D1_RECT_F& rect, Font font, const D2D1_COLOR_F& color, Align align,
                  bool wrap) {
    D2D1_RECT_F area = rect;
    if (rtl_) {
        area.left = width_ - rect.right;
        area.right = width_ - rect.left;
    }
    const auto text_layout = layout(value, std::max(area.right - area.left, 1.0f), font, wrap);
    if (!text_layout) return;
    text_layout->SetMaxHeight(std::max(area.bottom - area.top, 1.0f));
    // Leading and trailing follow the reading direction by themselves.
    text_layout->SetTextAlignment(align == Align::center ? DWRITE_TEXT_ALIGNMENT_CENTER
                                  : align == Align::trailing ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                             : DWRITE_TEXT_ALIGNMENT_LEADING);
    text_layout->SetParagraphAlignment(wrap ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    D2D1_MATRIX_3X2_F current;
    target_->GetTransform(&current);
    target_->SetTransform(upright_);
    target_->DrawTextLayout({area.left, area.top}, text_layout.Get(), brush(color), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    target_->SetTransform(current);
}

void Canvas::text_with_symbol(std::wstring value, const D2D1_RECT_F& rect, wchar_t symbol, const D2D1_COLOR_F& color,
                              const D2D1_COLOR_F& plate) {
    constexpr UINT32 kSpaces = 6;  // that do not break: the room the plate takes in the line
    const std::size_t at = value.find(L'^');
    if (at != std::wstring::npos) value.replace(at, 1, kSpaces, L'\u00A0');
    text(value, rect, Font::text, color, Align::center, true);
    const auto text_layout = at == std::wstring::npos ? nullptr : layout(value, rect.right - rect.left, Font::text, true);
    if (!text_layout) return;
    text_layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    DWRITE_HIT_TEST_METRICS room{};
    UINT32 count = 0;
    if (FAILED(text_layout->HitTestTextRange(static_cast<UINT32>(at), kSpaces, 0, 0, &room, 1, &count)) || !count) return;
    const float along = room.left + room.width / 2;
    const D2D1_POINT_2F centre{rtl_ ? rect.right - along : rect.left + along, rect.top + room.top + room.height / 2};
    fill({centre.x - 11, centre.y - 10, centre.x + 11, centre.y + 10}, 4, plate);
    glyph(symbol, centre, 11, color);
}

void Canvas::turned_text(const std::wstring& value, const D2D1_RECT_F& rect, Font font, const D2D1_COLOR_F& color,
                         D2D1_POINT_2F centre, float degrees) {
    const float x = rtl_ ? width_ - centre.x : centre.x;
    const float half_width = (rect.right - rect.left) / 2, half_height = (rect.bottom - rect.top) / 2;
    const auto text_layout = layout(value, half_width * 2, font, false);
    if (!text_layout) return;
    text_layout->SetReadingDirection(DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    text_layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    text_layout->SetMaxHeight(half_height * 2);
    text_layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    D2D1_MATRIX_3X2_F current;
    target_->GetTransform(&current);
    target_->SetTransform(D2D1::Matrix3x2F::Rotation(degrees, {x, centre.y}) * *D2D1::Matrix3x2F::ReinterpretBaseType(&upright_));
    target_->DrawTextLayout({x - half_width, centre.y - half_height}, text_layout.Get(), brush(color));
    target_->SetTransform(current);
}

void Canvas::glyph(wchar_t symbol, D2D1_POINT_2F centre, float size, const D2D1_COLOR_F& color) {
    const float x = rtl_ ? width_ - centre.x : centre.x;
    const auto text_layout = layout(std::wstring(1, symbol), size * 2, Font::icon, false);
    if (!text_layout) return;
    text_layout->SetFontSize(size, {0, 1});
    text_layout->SetReadingDirection(DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    text_layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    text_layout->SetMaxHeight(size * 2);
    text_layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    D2D1_MATRIX_3X2_F current;
    target_->GetTransform(&current);
    target_->SetTransform(upright_);
    target_->DrawTextLayout({x - size, centre.y - size}, text_layout.Get(), brush(color));
    target_->SetTransform(current);
}

void Canvas::image(HICON icon, const D2D1_RECT_F& rect) {
    ICONINFO parts{};
    if (!icon || !GetIconInfo(icon, &parts)) return;
    BITMAP size{};
    const HDC dc = CreateCompatibleDC(nullptr);
    if (dc && parts.hbmColor && GetObjectW(parts.hbmColor, sizeof(size), &size)) {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(info.bmiHeader), size.bmWidth, -size.bmHeight, 1, 32, BI_RGB};
        std::vector<std::uint32_t> pixels(static_cast<std::size_t>(size.bmWidth) * size.bmHeight);
        if (GetDIBits(dc, parts.hbmColor, 0, size.bmHeight, pixels.data(), &info, DIB_RGB_COLORS)) {
            // Older pictures have no alpha: their mask says, in white, where nothing is drawn.
            if (std::ranges::none_of(pixels, [](std::uint32_t pixel) { return pixel >> 24 != 0; })) {
                std::vector<std::uint32_t> mask(pixels.size());
                const bool known = GetDIBits(dc, parts.hbmMask, 0, size.bmHeight, mask.data(), &info, DIB_RGB_COLORS) != 0;
                for (std::size_t i = 0; i < pixels.size(); ++i) {
                    if (!known || !(mask[i] & 0xFFFFFF)) pixels[i] |= 0xFF000000;
                }
            }
            for (std::uint32_t& pixel : pixels) {  // Direct2D wants the colours multiplied by alpha
                const std::uint32_t a = pixel >> 24;
                const auto scaled = [&](int shift) { return ((pixel >> shift & 0xFF) * a / 255) << shift; };
                pixel = a << 24 | scaled(16) | scaled(8) | scaled(0);
            }
            ComPtr<ID2D1Bitmap> bitmap;
            const auto properties =
                D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            if (SUCCEEDED(target_->CreateBitmap(D2D1::SizeU(size.bmWidth, size.bmHeight), pixels.data(), size.bmWidth * 4,
                                                properties, &bitmap))) {
                // Never mirrored, unlike the page around it in languages from right to left.
                D2D1_MATRIX_3X2_F current;
                target_->GetTransform(&current);
                target_->SetTransform(upright_);
                target_->DrawBitmap(bitmap.Get(), rtl_ ? D2D1::RectF(width_ - rect.right, rect.top, width_ - rect.left, rect.bottom) : rect, opacity_);
                target_->SetTransform(current);
            }
        }
    }
    if (dc) DeleteDC(dc);
    DeleteObject(parts.hbmColor);
    DeleteObject(parts.hbmMask);
}

void Canvas::place(D2D1_POINT_2F corner, float scale, float width) {
    whole_ = width_;
    width_ = width;
    const float left = rtl_ ? whole_ - corner.x - scale * width : corner.x;
    const auto placed = D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(left, corner.y);
    const auto flip = rtl_ ? D2D1::Matrix3x2F::Scale(-1, 1) * D2D1::Matrix3x2F::Translation(width, 0) : D2D1::Matrix3x2F::Identity();
    upright_ = placed;
    target_->SetTransform(flip * placed);
}

void Canvas::restore() {
    width_ = whole_;
    upright_ = D2D1::Matrix3x2F::Identity();
    target_->SetTransform(mirror_);
}

void Canvas::clip(const D2D1_RECT_F& rect) { target_->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_ALIASED); }
void Canvas::unclip() { target_->PopAxisAlignedClip(); }

float Canvas::text_height(const std::wstring& value, float width, Font font) const {
    DWRITE_TEXT_METRICS metrics{};
    const auto text_layout = layout(value, width, font, true);
    return text_layout && SUCCEEDED(text_layout->GetMetrics(&metrics)) ? metrics.height : 0.0f;
}

float Canvas::text_width(const std::wstring& value, Font font) const {
    DWRITE_TEXT_METRICS metrics{};
    const auto text_layout = layout(value, 4000, font, false);
    return text_layout && SUCCEEDED(text_layout->GetMetrics(&metrics)) ? metrics.widthIncludingTrailingWhitespace : 0.0f;
}

std::size_t Canvas::position_at(const std::wstring& value, float offset, Font font) const {
    std::size_t best = 0;
    float distance = std::abs(offset);
    for (std::size_t i = 1; i <= value.size(); ++i) {
        const float d = std::abs(offset_of(value, i, font) - offset);
        if (d < distance) {
            distance = d;
            best = i;
        }
    }
    return best;
}

float Canvas::offset_of(const std::wstring& value, std::size_t position, Font font) const {
    return text_width(value.substr(0, position), font);
}

}  // namespace monilux
