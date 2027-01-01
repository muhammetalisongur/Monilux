#pragma once

#include <windows.h>

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/key_binding.h"
#include "core/text_edit.h"
#include "core/tween.h"
#include "ui/accessibility.h"
#include "ui/canvas.h"

namespace monilux {

// One row of a page. The window only draws rows and reports what the user did.
struct Item {
    // time: selected is the minute of the day, alue it as text, changed gets the new one.
    // place: a row dragged among the place rows beside it; selected is where it is, changed gets
    // where it goes.
    // strip: `pictures` beside each other, only to look at.
    // banner: a large picture with a title and a line under it.
    // colour: a field of hues, drawn in the first of `pictures`, with the colour now and the one
    // before beside it; a press on that is `clicked`.
    enum class Kind { heading, toggle, choice, segments, slider, action, field, key, note, time, place, strip, colour, banner };
    Kind kind = Kind::note;
    wchar_t icon = 0;      // of a card, in the icon font; the rows under it line up with its words
    HICON picture = nullptr;  // of a joined row, in place of a symbol; stays the caller's
    HICON preview = nullptr;  // action: a small view beside its button, 16 to 9; stays the caller's
    std::wstring id;       // stable across rebuilds: animation and editing state hang on it
    std::wstring label;
    std::wstring detail;
    std::wstring button;   // action, field, choice and slider rows
    std::wstring value;    // field content, key name; choice: shown while nothing is selected
    std::wstring placeholder;           // field: shown while empty
    std::vector<std::wstring> options;  // choice and segments; field: results, offered in a list
    std::vector<HICON> pictures;        // choice: one beside each option, or none; strip: all; they stay the caller's
    std::vector<bool> marks;            // choice with a grid: which are chosen, where that can be several
    std::vector<unsigned> colours;      // choice with a grid: plain ones in place of pictures
    std::function<HICON(int)> views;    // choice: the options are small pictures, 16 to 9, asked for when they are seen
    bool grid = false;     // choice with views: they are always there, larger, without a row of their own
    float picture_width = 100, picture_height = 56;  // strip and grid: of one; a grid may widen them to fill its lines
    int selected = 0;      // choice: -1 for none, when choosing does something once; the first option stands out then
    std::wstring value_short;  // choice: in place of a value that does not fit; only the arrow while open
    std::wstring under;    // the choice whose open list this row belongs to: hidden while it is closed
    bool stays = false;    // choice: the list stays open, and choosing the same again counts
    int level = 0;         // slider, 0 .. 100
    int progress = -1;     // action: 0 .. 100 shows a bar in place of its button
    bool on = false;
    bool enabled = true;
    bool quiet = false;    // action: a secondary button
    bool removes = false;  // action: takes something away or resets it: its button is red
    bool done = false;     // action: its button only says, in green, that it is done
    bool anywhere = false; // action: a click beside the button counts too
    bool reading = false;  // note: words to be read, not a remark: larger and in the colour of text
    bool joined = false;   // part of the card above
    int fold = 0;          // action: 1 a closed section, 2 an open one; 0 an ordinary row
    bool glyphs = false;   // segments: the options are icon-font symbols
    FieldKind field_kind = FieldKind::text;

    // colour: where it is in the field, from 0 to 1; its options are the words for across, down, now and before.
    float across = 0, down = 0;
    unsigned colour = 0, colour_before = 0;
    std::function<void(float, float)> pointed;
    std::function<void()> released;  // slider and colour: the hand let go

    std::function<void(bool)> toggled;
    std::function<std::wstring(int)> says;              // slider: its detail, following the hand
    std::function<void(int)> changed;                   // chosen option, suggestion or slider value
    std::function<void()> clicked;                      // action rows; key: remove it
    std::function<void(const std::wstring&)> submitted;  // field: Enter, its button or leaving it
    std::function<void(std::optional<KeyBinding>)> captured;
    std::function<std::vector<std::wstring>(const KeyBinding&)> key_parts;  // the names on its keys
    std::function<std::wstring(const KeyBinding&)> key_owner;               // what uses it now, empty when free
};

struct SettingsText {
    std::wstring title, press_a_key, numbers_only, reserved, needs_modifier, cancel, remove, hex_only, save, key_ready, key_taken;
};

struct SettingsPage {
    int id = 0;  // stays the same while other pages come and go
    wchar_t icon = 0;
    std::wstring name;
    bool bottom = false;      // at the lower end of the list
    std::wstring badge = {};  // something waits there; a dot where only the icons fit
};

// A question over the window: what will change, from what to what, before it does.
struct Question {
    struct Line {
        std::wstring label, before, after;
    };
    std::wstring title, text;
    std::vector<Line> lines;
    std::wstring note, confirm;
    std::function<void()> confirmed;
};

struct SettingsModel {
    std::function<std::vector<SettingsPage>()> pages;
    std::function<std::vector<Item>(int page_id)> items;
    std::function<SettingsText()> text;
    std::function<bool()> rtl;
    std::function<void(bool)> capturing;  // assigned keys must be released meanwhile
    std::function<void()> closed;
    std::function<void(HWND)> in_front;  // came to the front, or was put somewhere else
};

// Exists only while open; every resource is released when it closes.
class SettingsWindow {
public:
    explicit SettingsWindow(SettingsModel model) : model_(std::move(model)) {}
    SettingsWindow(const SettingsWindow&) = delete;
    SettingsWindow& operator=(const SettingsWindow&) = delete;
    ~SettingsWindow() { close(); }

    void open();  // or bring to the front
    void show_page(int id);  // of the open window
    void refresh();  // the model changed
    void show_row(int page, const std::wstring& id);  // with its list open, if it has one
    // One row alone, without asking the model for the page: for what follows the hand.
    void change(const std::wstring& id, const std::function<void(Item&)>& edit);
    void hint(const std::wstring& id, const std::wstring& text) { show_hint(id, text); }  // beside a row, for a moment
    void ask(Question question);
    void captured_key(unsigned key, unsigned modifiers);  // ignored unless a key is being chosen
    void close();
    HWND handle() const { return window_; }

private:
    struct Placed {
        D2D1_RECT_F card{}, control{}, button{};
        D2D1_RECT_F save{};     // key being chosen: beside the button that cancels
        float below = 0;  // height the card background reaches further, over joined rows
        float inset = 16;       // where its words start
        std::size_t head = 0;   // the row that carries its card
        int columns = 0;        // an open choice: its options as tiles under the row
        float tile_width = 0;
    };

    float page_top(int page) const;
    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam);
    void layout();
    D2D1_RECT_F tile_rect(std::size_t index, int option) const;  // where the page is not scrolled
    int tile_at(std::size_t index, D2D1_POINT_2F content) const;  // -1 none
    // The options of segments, `chosen` between two of them while it glides. More than fit keep
    // their own width between two arrows, and the row moves so that the chosen one is in its middle.
    struct Segments {
        std::vector<D2D1_RECT_F> cells;
        D2D1_RECT_F area{};    // where they are seen
        bool arrows = false;  // on both sides of that area
    };
    Segments segment_cells(std::size_t index, float chosen) const;
    int segment_arrow(std::size_t index, D2D1_POINT_2F content) const;  // -1 back, 1 on, 0 neither
    void set_colour(std::size_t index, D2D1_POINT_2F content);
    void tell_colour();  // where the hand is now, a few times a second
    bool colour_key(int key);
    bool grid_key(int key);  // the arrows and Enter among the pictures of a grid
    void draw_tiles(std::size_t index, D2D1_RECT_F card);
    std::optional<std::size_t> popup() const;  // the open list or picker that floats over the page
    void reveal(const std::wstring& id);       // scrolls so that an opened card can be seen
    void draw();
    // settings_question.cpp
    struct QuestionShape {
        D2D1_RECT_F card{}, title{}, text{}, lines{}, note{}, buttons[2]{};  // cancel, confirm
    };
    QuestionShape question_shape() const;
    void draw_question(std::uint64_t now);
    void answer(bool yes);
    void question_key(int key);
    int question_button_at(D2D1_POINT_2F at) const;  // -1 none
    std::vector<AccessNode> question_nodes() const;
    // What a screen reader sees, and what it can do.
    std::vector<AccessNode> access_nodes() const;
    void access_invoke(const std::wstring& id);
    void access_set(const std::wstring& id, int value);
    void access_text(const std::wstring& id, const std::wstring& value);
    void draw_item(std::size_t index, std::uint64_t now, float rise);
    const std::wstring& choice_value(const Item& item, const D2D1_RECT_F& control) const;  // the short one where the long one does not fit
    float entrance(std::size_t row, std::uint64_t now) const;  // 0 .. 1
    void animate();
    bool moving(std::uint64_t now) const;
    void select_page(int page);
    void activate(std::size_t index, D2D1_POINT_2F at);
    void click(D2D1_POINT_2F at, bool shift);
    void key_down(int key);
    void stop_capture();
    void save_capture();
    std::vector<std::wstring> capture_parts(const Item& item) const;  // keys held now, or the ones chosen
    float chip_width(const std::wstring& name) const;
    void focus_field(const std::wstring& id);
    void leave_field();
    void submit(const std::wstring& id);
    void type(const std::wstring& text);
    void set_slider(std::size_t index, float x);
    // Rows of the kind place that lie together: the first and the last.
    std::pair<std::size_t, std::size_t> places(std::size_t index) const;
    void carry(float y);  // the pointer, on the page
    bool move_place(std::size_t index, int to);
    // The list of an open choice floats over the page and scrolls by itself.
    void offer_results();
    void open_list(std::size_t index);
    void close_list();
    void hide_rows();  // those of lists that are not open
    D2D1_RECT_F list_rect(std::size_t index) const;
    void choose(std::size_t index, int option);
    void draw_list();
    // The time picker is a list with columns: hours, minutes and, with 12 hours, AM and PM.
    bool picker_open() const;
    int picker_columns() const { return halves_ ? 3 : 2; }
    D2D1_RECT_F column_rect(std::size_t index, int column) const;
    int picker_row(std::size_t index, D2D1_POINT_2F at, int& column) const;  // -1 none, -2 up, -3 down
    void scroll_column(int column, float target);
    void pick_time(std::size_t index, int column, int row);
    void draw_picker(std::size_t index);
    void scroll_to(float target);    // Scrollbars of the page and of an open list: drag, click beside the thumb, or arrows.
    enum class Bar { none, page };
    struct BarShape {
        D2D1_RECT_F up{}, track{}, down{};
        float visible = 0, content = 0, scroll = 0;
    };
    std::optional<BarShape> bar_shape(Bar which) const;
    Bar bar_at(D2D1_POINT_2F at) const;
    void press_bar(Bar which, D2D1_POINT_2F at);
    void drag_bar(float y);
    void move_bar(float target, bool gently);
    void step_bar();
    void release_bar();
    void draw_bar(Bar which);
    D2D1_POINT_2F point(LPARAM lparam) const;  // in unmirrored layout coordinates
    std::optional<std::size_t> item_at(D2D1_POINT_2F at) const;
    bool reacts(std::size_t index, D2D1_POINT_2F content) const;
    std::optional<std::size_t> find(const std::wstring& id) const;
    float page_scroll() const;
    std::uint32_t ms(std::uint32_t duration) const { return animations_ ? duration : 0; }
    void show_hint(const std::wstring& id, const std::wstring& text);

    SettingsModel model_;
    Accessibility access_;
    Canvas canvas_;
    HWND window_ = nullptr;
    UINT dpi_ = 96;
    bool light_ = false, backdrop_ = false, animations_ = true, rtl_ = false;
    SettingsText text_;

    std::vector<SettingsPage> pages_;
    int page_id_ = 0;
    Question question_;
    bool asking_ = false;
    Tween question_in_;
    int question_focus_ = 0, question_hover_ = -1;
    std::vector<Item> items_;
    std::vector<Placed> placed_;
    int page_ = 0;
    float content_height_ = 0;
    // The client size in DIPs and what follows from it (see layout()).
    float width_ = 860, height_ = 620, side_ = 230, left_ = 254, right_ = 836;
    float wanted_width_ = 860, wanted_height_ = 620;  // the size the user left it at
    bool compact() const { return side_ < 100; }  // the menu shows icons only
    D2D1_RECT_F page_rect(int i) const;

    std::map<std::wstring, TextEdit> edits_;
    std::map<std::wstring, Tween> switches_, hovers_, picks_, levels_;  // segments, sliders
    Tween list_;            // 0 closed .. 1 open
    std::wstring closing_;  // the list that is still fading out
    std::uint64_t entered_ = 0;  // when the page came in: its rows follow one by one
    std::optional<KeyBinding> chosen_key_;             // while capturing_, until it is saved
    unsigned shown_modifiers_ = 0, held_modifiers_ = 0;
    std::wstring focused_field_, expanded_, capturing_, hint_id_, hint_, dragging_, carried_;
    float carry_grab_ = 0;  // from the top of the carried row to the pointer
    std::wstring hovered_;
    int hovered_page_ = -1;
    std::wstring offered_;  // the results already offered, so that a closed list stays closed
    bool colour_waits_ = false;  // moved since it was told
    ULONGLONG colour_told_ = 0;
    int arrow_hover_ = 0;  // of the segments under the mouse
    int list_hover_ = -1;  // highlighted entry of the open list
    float column_scroll_[3]{};   // of the picker
    bool halves_ = false;        // the picker has a column for AM and PM
    int picker_column_ = 0, picker_hover_ = -1;  // hover: column * 100 + row
    std::map<std::wstring, Tween> tops_, depths_;  // cards glide to their place and grow
    std::map<std::wstring, Tween> appear_;       // rows that have just come onto the page
    Bar bar_hover_ = Bar::none, bar_held_ = Bar::none;
    float bar_grab_ = 0;   // pointer to thumb top while dragging
    int bar_direction_ = 0;  // held arrow: -1 up, 1 down, 0 dragging the thumb
    D2D1_POINT_2F pointer_{};
    int focus_ = -1;  // keyboard focus on an item, -1 until Tab is used
    std::wstring clicked_;  // the row clicked last: Tab goes on from there
    Tween scroll_, selection_;
    float scroll_target_ = 0;
    bool caret_on_ = true;
    bool selecting_ = false;
    bool tracking_ = false;
};

}  // namespace monilux
