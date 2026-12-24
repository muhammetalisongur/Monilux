#pragma once

#include <windows.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "core/flyout_layout.h"
#include "core/tween.h"
#include "ui/accessibility.h"
#include "ui/canvas.h"

namespace monilux {

struct FlyoutRow {
    enum class Kind { brightness, contrast, volume };
    std::wstring label;
    int percent = 0;
    std::wstring id;  // the monitor; empty for the one slider of all
    Kind kind = Kind::brightness;
    bool expandable = false, expanded = false;  // has further sliders under it
};

struct FlyoutChip {
    wchar_t glyph = 0;
    std::wstring name;
    bool active = false;
};

struct FlyoutText {
    std::wstring refreshing, up_to_date, one_slider, each_monitor, read_again, settings, theme, contrast, volume, screens_off;
    bool rtl = false;
    std::vector<FlyoutChip> profiles;  // saved ones
};

struct FlyoutCallbacks {
    std::function<FlyoutText()> text;
    std::function<void()> settings;
    std::function<void()> theme;  // switch between light and dark
    std::function<void(const FlyoutRow& row, int percent)> level;  // moved by the user
    std::function<void()> link;
    std::function<void()> refresh;
    std::function<void()> closed;
    std::function<void(int index)> profile;
    std::function<void(const std::wstring& id)> expand;  // show or hide further sliders
    std::function<void()> screens_off;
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
    // Shows the levels for a moment without taking the focus: the answer to a shortcut.
    void peek(const std::vector<FlyoutRow>& rows, bool linked, POINT anchor);
    void update(const std::vector<FlyoutRow>& rows, bool linked);
    // Values are being read again: the refresh button turns until this is cleared.
    void set_busy(bool busy);
    void close();
    void theme_changed();  // light or dark switched while open  // animated

private:
    static constexpr int kButtons = 5;  // settings, link, refresh, theme, screens off
    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam);
    bool create();
    void destroy();
    void place();
    void appear(const std::vector<FlyoutRow>& rows, bool linked, POINT anchor, bool activate);
    void animate();  // repaint now and keep the timer while anything moves
    bool moving(std::uint64_t now) const;
    void paint();
    void draw();
    void draw_row(int index, std::uint64_t now);
    void draw_footer(std::uint64_t now);
    void draw_hint(int button, const std::wstring& hint);
    std::vector<AccessNode> access_nodes() const;
    void access_invoke(const std::wstring& id);
    std::wstring button_name(int button) const;
    void set_percent(int row, int percent, std::uint32_t duration);
    void move_slider(int row, int percent, std::uint32_t duration);
    void hover(int control);
    void press(int button);
    int chips() const { return std::min(static_cast<int>(strings_.profiles.size()), flyout::kMostProfiles); }
    int buttons() const { return kButtons + chips(); }  // footer buttons, then profiles
    int full_height() const { return flyout_height(shapes_); }
    Rect button_bounds(int button) const;
    int rows() const { return static_cast<int>(rows_.size()); }
    // Sliders first, then the buttons, then the expanders of the rows; -1 none.
    int control_at(POINT dips) const;
    std::uint32_t ms(std::uint32_t duration) const { return animations_ ? duration : 0; }
    POINT to_dips(LPARAM lparam) const;

    struct Row {
        FlyoutRow data;
        int percent = 0;
        Tween shown;  // what the slider displays
        Tween hover;
    };

    FlyoutCallbacks callbacks_;
    Accessibility access_;
    std::vector<Row> rows_;
    RowShapes shapes_;
    Tween button_hover_[kButtons + flyout::kMostProfiles];
    FlyoutText strings_;
    Canvas canvas_;
    Tween height_;
    Tween slide_;  // 1 = out of sight, 0 = in place
    bool linked_ = false;
    bool busy_ = false;
    bool closing_ = false;
    bool peeking_ = false;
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
};

}  // namespace monilux
