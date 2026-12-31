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
    enum class Kind { brightness, dimming, contrast, volume, choices };
    struct Choice {
        wchar_t glyph = 0;
        std::wstring name;
        bool active = false;
    };
    std::wstring label;
    int percent = 0;
    std::wstring id;  // the monitor; empty for the one slider of all
    Kind kind = Kind::brightness;
    bool expandable = false, expanded = false;  // has more under it
    std::vector<Choice> choices;  // buttons: inputs, power
    // Its button that joins it with other monitors: marked waits for the second one.
    enum class Pair { none, free, marked, joined };
    Pair pair = Pair::none;
    bool inside = false;  // of the open group above it: moves with that
    std::wstring range;   // what the slider stands for on the monitor, when that is not everything
};

struct FlyoutChip {
    wchar_t glyph = 0;
    std::wstring name;
    bool active = false;
};

struct FlyoutText {
    std::wstring one_slider, each_monitor, settings, theme, screens_off, pair_join, pair_next, pair_split, undo, hold;
    bool rtl = false;
    std::vector<FlyoutChip> profiles;  // saved ones
    // Which footer buttons the user wants to see.
    bool show_settings = true, show_link = true, show_theme = true, show_screens_off = true;
    bool show_hold = false, holding = false;  // the schedule waits
    std::vector<std::wstring> hold_options;   // for how long; the first one goes on
    int hold_choice = 0;
    std::wstring hold_title;
    std::wstring update;  // a new version waits in the settings: a dot on their button
    std::wstring none;    // stands where the cards would be when there is no monitor to show
    bool show_undo = false;  // there is something to take back
    std::wstring focus, present, sound;
    bool show_focus = false, focusing = false;
    bool show_present = false, presenting = false;
    bool show_sound = false, sounding = false;  // on all monitors together
    std::wstring night;  // what the button would do
    bool show_night = false, night_on = false;
    bool movable = true;  // the cards can be put in another order
};

struct FlyoutCallbacks {
    std::function<FlyoutText()> text;
    std::function<void()> settings;
    std::function<void()> theme;  // switch between light and dark
    std::function<void(const FlyoutRow& row, int percent)> level;  // moved by the user
    std::function<void()> link;
    std::function<void()> closed;
    std::function<void(int index)> profile;
    std::function<void(const std::wstring& id)> expand;  // show or hide further sliders
    std::function<void()> screens_off;
    std::function<void(const std::wstring& id)> pair;  // join the monitor with others, or part it
    std::function<void()> undo;
    std::function<void(int choice)> hold;  // one of its options
    std::function<void(const std::vector<std::wstring>& ids)> order;  // the cards from top to bottom
    std::function<void(const std::wstring& id, int choice)> choose;  // a button of an open card
    std::function<void()> focus, present, sound;  // on or off
    std::function<void()> night;  // the night light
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
    // `opening`: the window has just been created, so its height is taken at once instead of gliding.
    void update(const std::vector<FlyoutRow>& rows, bool linked, bool opening = false);
    void close();  // animated
    void theme_changed();  // light or dark switched while open

private:
    static constexpr int kMostChoices = 16;
    static constexpr int kMostHolds = 6;
    static constexpr int kButtons = 10;  // settings, link, theme, screens off, undo, hold, focus, presentation, sound, night light
    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam);
    bool create();
    void destroy();
    void place();
    void frame();  // one step of the motion
    void pace();   // the next one, with the screen while the window slides
    void appear(const std::vector<FlyoutRow>& rows, bool linked, POINT anchor, bool activate);
    void animate();  // repaint now and keep the timer while anything moves
    bool moving(std::uint64_t now) const;
    void paint();
    void take_picture();  // what is seen while the window slides
    void draw();
    void draw_row(int index, std::uint64_t now);
    void draw_footer(std::uint64_t now);
    void draw_hint(Rect about, const std::wstring& hint);
    std::wstring pair_name(int row) const;
    std::vector<AccessNode> access_nodes() const;
    void access_invoke(const std::wstring& id);
    std::wstring button_name(int button) const;
    void draw_card(int index, std::uint64_t now);
    void draw_choices(int index, float lift, std::uint64_t now);
    float top_at(int row, std::uint64_t now) const;     // a row on its way to its place
    float card_bottom(int row, std::uint64_t now) const;
    std::vector<int> tab_order() const;
    // Controls: rows, footer buttons and profiles, card headers, the buttons in cards, then those that join.
    int header_control(int row) const { return rows() + buttons() + row; }
    int choice_control(int row, int choice) const { return 2 * rows() + buttons() + row * kMostChoices + choice; }
    int pair_control(int row) const { return choice_control(rows(), 0) + row; }
    int hold_control(int index) const { return pair_control(rows()) + index; }
    // How long the schedule waits is chosen in a drawer that opens above the footer.
    void open_holds(bool open);
    void choose_hold(int index);
    void mark_hold();  // the option in force fills with colour
    void list_holds();
    int holds() const { return static_cast<int>(holds_.size()); }
    int drawer_height() const;
    Rect hold_rect(int index) const;  // where it lies once the drawer is open
    void draw_drawer(float top, float open, std::uint64_t now);
    int window_height(std::uint64_t now) const;
    // Cards that are put in another order; one with what is open under it is a block.
    std::vector<int> heads() const;  // the first row of every block
    int block_end(int head) const;
    bool carried(int row) const;  // in the block that lies over the others
    void grab(POINT p);
    void carry(int moved);
    void drop();
    void move_card(int direction);  // by the keyboard
    void set_percent(int row, int percent, std::uint32_t duration);
    void move_slider(int row, int percent, std::uint32_t duration);
    void hover(int control);
    void point_at(POINT p);
    void track_pointer();
    void press(int button);
    int chips() const { return std::min(static_cast<int>(strings_.profiles.size()), flyout::kMostProfiles); }
    int buttons() const { return kButtons + chips(); }  // footer buttons, then profiles
    bool shown(int button) const;  // a footer button
    bool footer() const;           // any of them
    bool lit(int button) const;    // what it stands for is on
    int full_height() const { return flyout_height(shapes_, chips(), footer()); }
    Rect button_bounds(int button) const;
    Rect resting_bounds(int button) const;  // with the drawer closed
    int rows() const { return static_cast<int>(rows_.size()); }
    int control_at(POINT dips) const;
    std::uint32_t ms(std::uint32_t duration) const { return animations_ ? duration : 0; }
    POINT to_dips(LPARAM lparam) const;

    struct Row {
        FlyoutRow data;
        int percent = 0;
        Tween shown;  // what the slider displays
        Tween hover, header;
        Tween top, in;  // gliding to its place, coming in
    };

    struct Carry {
        int head = -1;  // the row that was taken hold of
        int from_y = 0, place = 0;
        bool on = false;  // moved far enough to be meant
    };

    FlyoutCallbacks callbacks_;
    Carry carry_;
    std::wstring lifted_;             // drawn over the others until it lies in its place
    std::uint64_t settled_at_ = 0;
    Accessibility access_;
    std::vector<Row> rows_;
    RowShapes shapes_;
    Tween button_hover_[kButtons + flyout::kMostProfiles];
    FlyoutText strings_;
    Canvas canvas_;
    Tween height_;    // without the drawer
    Tween drawer_;    // its height
    bool drawer_open_ = false;
    std::vector<int> holds_;  // the options in it: going on is there only while the schedule waits
    Tween hold_hover_[kMostHolds], hold_fill_[kMostHolds];
    Tween slide_;  // 1 = out of sight, 0 = in place
    bool linked_ = false;
    bool closing_ = false;
    bool peeking_ = false;
    bool animations_ = true;
    HWND window_ = nullptr;
    POINT anchor_{};
    RECT home_{};  // where the window rests
    int shift_ = 0;  // pixels, of the contents, while it slides out from under a taskbar at the top
    bool pacing_ = false;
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
