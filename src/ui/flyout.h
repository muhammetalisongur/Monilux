#pragma once

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <functional>
#include <string>
#include <vector>

#include "core/flyout_layout.h"
#include "core/tween.h"

namespace monilux {

struct FlyoutRow {
    std::wstring label;
    int percent = 0;
};

struct FlyoutCallbacks {
    std::function<void(int row, int percent)> level;  // moved by the user
    std::function<void()> link;
    std::function<void()> refresh;
    std::function<void()> closed;
};

// The window and every graphics resource exist only while it is open. Motion follows the
// Windows "Animation effects" setting, and a timer runs only while something moves.
class Flyout {
public:
    explicit Flyout(FlyoutCallbacks callbacks) : callbacks_(std::move(callbacks)) {}
    Flyout(const Flyout&) = delete;
    Flyout& operator=(const Flyout&) = delete;
    ~Flyout() { destroy(); }

    bool is_open() const { return window_ != nullptr && !closing_; }
    // Opens near `anchor` (screen coordinates), or updates the open window.
    void show(const std::vector<FlyoutRow>& rows, bool linked, POINT anchor);
    void update(const std::vector<FlyoutRow>& rows, bool linked);
    // Values are being read again: the refresh button turns until this is cleared.
    void set_busy(bool busy);
    void close();  // animated

private:
    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam);
    bool create();
    void destroy();
    void place();
    void animate();  // repaint now and keep the timer while anything moves
    bool moving(std::uint64_t now) const;
    void paint();
    void draw(ID2D1RenderTarget* target);
    void draw_row(ID2D1RenderTarget* target, int index, std::uint64_t now);
    void draw_footer(ID2D1RenderTarget* target, std::uint64_t now);
    void set_percent(int row, int percent, std::uint32_t duration);
    void move_slider(int row, int percent, std::uint32_t duration);
    void hover(int control);
    void press(int button);
    int buttons() const { return 2; }
    int rows() const { return static_cast<int>(rows_.size()); }
    int control_at(POINT dips) const;  // sliders first, then the buttons; -1 none
    std::uint32_t ms(std::uint32_t duration) const { return animations_ ? duration : 0; }
    POINT to_dips(LPARAM lparam) const;

    struct Row {
        std::wstring label;
        int percent = 0;
        Tween shown;  // what the slider displays
        Tween hover;
    };

    FlyoutCallbacks callbacks_;
    std::vector<Row> rows_;
    Tween button_hover_[2];
    Tween height_;
    Tween slide_;  // 1 = out of sight, 0 = in place
    bool linked_ = false;
    bool busy_ = false;
    bool closing_ = false;
    bool animations_ = true;
    std::uint64_t busy_since_ = 0;
    std::uint64_t done_until_ = 0;  // "Up to date" is shown until then
    HWND window_ = nullptr;
    POINT anchor_{};
    RECT home_{};  // where the window rests
    bool below_ = true;
    UINT dpi_ = 96;
    bool light_ = false;
    bool backdrop_ = false;
    bool tracking_ = false;
    int hovered_ = -1;
    int pressed_ = -1;
    int dragging_ = -1;
    int focus_ = -1;  // -1 until the keyboard is used
    int wheel_rest_ = 0;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> round_;
    Microsoft::WRL::ComPtr<IDWriteFactory> write_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> text_, value_, small_, glyph_;
};

}  // namespace monilux
