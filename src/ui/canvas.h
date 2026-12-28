#pragma once

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <wrl/client.h>

#include <functional>
#include <memory>
#include <string>

namespace monilux {

struct Palette {
    D2D1_COLOR_F background, card, text, secondary, track, hover, thumb, low, high, sun, danger;
};
Palette palette(bool light, bool backdrop);

D2D1_COLOR_F mix(const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float t);
bool animations_enabled();

// Rounded corners, dark title bar and, when transparency is on, the given backdrop.
// true: the client area must be painted with alpha.
bool style_window(HWND window, bool light, DWM_SYSTEMBACKDROP_TYPE type);

// Direct2D with a software target (no graphics driver in the process). Coordinates are
// device independent pixels. With `rtl` the whole layout is mirrored; text stays readable.
class Canvas {
public:
    bool create();
    void release();
    // Paints the window through a 32 bit bitmap whose alpha lets a backdrop through.
    void paint(HWND window, UINT dpi, float width, bool rtl, const std::function<void()>& draw);
    // For a window on the move: drawn once, then only copied, moved by `shift` pixels.
    void take_picture(SIZE pixels, UINT dpi, float width, bool rtl, const std::function<void()>& draw);
    void show_picture(HWND window, int shift);
    void drop_picture() { picture_.reset(); }
    bool has_picture() const { return picture_ != nullptr; }

    enum class Font { text, strong, title, caption, icon };
    enum class Align { leading, trailing, center };

    void clear(const D2D1_COLOR_F& color);
    void fade(float opacity) { opacity_ = opacity; }  // of everything drawn next
    void fill(const D2D1_RECT_F& rect, float radius, const D2D1_COLOR_F& color);
    // A rounded rectangle shading from 	op to ottom.
    void shade(const D2D1_RECT_F& rect, float radius, const D2D1_COLOR_F& top, const D2D1_COLOR_F& bottom);
    void outline(const D2D1_RECT_F& rect, float radius, const D2D1_COLOR_F& color, float width = 1.5f);
    void line(D2D1_POINT_2F from, D2D1_POINT_2F to, const D2D1_COLOR_F& color, float width);
    void gradient(D2D1_POINT_2F from, D2D1_POINT_2F to, const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float width);
    void circle(D2D1_POINT_2F centre, float radius, const D2D1_COLOR_F& color);
    void polygon(const D2D1_POINT_2F* points, int count, const D2D1_COLOR_F& fill, const D2D1_COLOR_F& edge);
    void text(const std::wstring& value, const D2D1_RECT_F& rect, Font font, const D2D1_COLOR_F& color,
              Align align = Align::leading, bool wrap = false);
    // Centred, wrapped text with a symbol of the icon font on a plate of its own where `value` has a ^.
    void text_with_symbol(std::wstring value, const D2D1_RECT_F& rect, wchar_t symbol, const D2D1_COLOR_F& color,
                          const D2D1_COLOR_F& plate);
    // Centred text turned by `degrees` around `centre`.
    void turned_text(const std::wstring& value, const D2D1_RECT_F& rect, Font font, const D2D1_COLOR_F& color,
                     D2D1_POINT_2F centre, float degrees);
    // An icon-font glyph of any size, centred on centre.
    void glyph(wchar_t symbol, D2D1_POINT_2F centre, float size, const D2D1_COLOR_F& color);
    void image(HICON icon, const D2D1_RECT_F& rect);
    // Until `restore`, coordinates are those of a picture of this width at another place and size.
    void place(D2D1_POINT_2F corner, float scale, float width);
    void restore();
    void clip(const D2D1_RECT_F& rect);
    void unclip();
    float text_height(const std::wstring& value, float width, Font font) const;
    float text_width(const std::wstring& value, Font font) const;
    // Character position under a horizontal offset from the start of the text, and back.
    std::size_t position_at(const std::wstring& value, float offset, Font font) const;
    float offset_of(const std::wstring& value, std::size_t position, Font font) const;

    bool rtl() const { return rtl_; }

private:
    struct Picture {
        Picture(HDC screen, SIZE pixels);
        Picture(const Picture&) = delete;
        Picture& operator=(const Picture&) = delete;
        ~Picture();
        SIZE size{};
        HDC dc = nullptr;
        HBITMAP bitmap = nullptr;
        HGDIOBJ previous = nullptr;  // set when everything above is there
    };
    void render(const Picture& picture, UINT dpi, float width, bool rtl, const std::function<void()>& draw);
    ID2D1SolidColorBrush* brush(const D2D1_COLOR_F& color);
    IDWriteTextFormat* format(Font font) const;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout(const std::wstring& value, float width, Font font, bool wrap) const;

    bool rtl_ = false;
    float opacity_ = 1;
    D2D1_MATRIX_3X2_F mirror_{};
    D2D1_MATRIX_3X2_F upright_ = D2D1::Matrix3x2F::Identity();  // for words, which are never mirrored
    float whole_ = 0;  // the width outside of a placed picture
    float width_ = 0;
    std::unique_ptr<Picture> picture_;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> solid_;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> round_;
    Microsoft::WRL::ComPtr<IDWriteFactory> write_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> formats_[5];
};

}  // namespace monilux
