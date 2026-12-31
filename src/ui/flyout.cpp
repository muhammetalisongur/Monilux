#include "ui/flyout.h"

#include <windowsx.h>
#include <dwmapi.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

#include "core/percent.h"
#include "platform/appearance.h"
#include "platform/programs.h"
#include "platform/system.h"
#include "ui/level_drawing.h"
#include "ui/shades.h"

namespace monilux {
namespace {

constexpr wchar_t kClass[] = L"Monilux.Flyout";
constexpr UINT_PTR kFrameTimer = 1;

constexpr UINT_PTR kPeekTimer = 3;
constexpr UINT kPeekMs = 1800;
constexpr UINT_PTR kDrawerTimer = 4;
constexpr UINT kChosenMs = 2000;  // long enough to read until when
constexpr int kDrawerTitle = 30;
constexpr UINT kFrameMs = 10;
constexpr std::uint32_t kValueMs = 260;
constexpr std::uint32_t kHoverMs = 120;
// As measured on the Quick Settings of Windows 11; the same on Windows 10.
constexpr std::uint32_t kOpenMs = 250;
constexpr std::uint32_t kCloseMs = 167;
constexpr UINT kSlideMessage = WM_APP + 1;
constexpr UINT kPressMessage = WM_APP + 2;  // WPARAM: a button to press once the caller has been answered
constexpr int kWheelStep = 5;
constexpr int kEdgeGap = 12;  // to the taskbar and the side of the screen, as in Windows
// The footer from its start; undo comes and goes, so it stands last and moves nothing.
constexpr int kFromStart[] = {3, 2, 1, 6, 7, 8, 9, 5, 4};
constexpr wchar_t kLinkGlyph[] = L"\uE71B";
constexpr wchar_t kSettingsGlyph[] = L"\uE713";

D2D1_RECT_F to_d2d(const Rect& r) {
    return D2D1::RectF(static_cast<float>(r.left), static_cast<float>(r.top), static_cast<float>(r.right),
                       static_cast<float>(r.bottom));
}

// GetTickCount64 moves in steps of 16 ms, too coarse for a slide that follows the screen.
std::uint64_t ticks() {
    static const std::int64_t frequency = [] {
        LARGE_INTEGER value;
        QueryPerformanceFrequency(&value);
        return value.QuadPart;
    }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<std::uint64_t>(now.QuadPart / frequency * 1000 + now.QuadPart % frequency * 1000 / frequency);
}

// The taskbar at that edge of a monitor, if the window can slide out from behind it: with a
// monitor on the other side it would be seen there. nullptr otherwise.
HWND taskbar_to_hide_behind(HMONITOR monitor, const RECT& home, bool below) {
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    const LONG tall = home.bottom - home.top;
    const RECT beyond = below ? RECT{home.left, info.rcMonitor.bottom, home.right, info.rcMonitor.bottom + tall}
                              : RECT{home.left, info.rcMonitor.top - tall, home.right, info.rcMonitor.top};
    if (MonitorFromRect(&beyond, MONITOR_DEFAULTTONULL)) return nullptr;
    const auto fits = [&](HWND bar) {
        RECT r{};
        if (!bar || !IsWindowVisible(bar) || !GetWindowRect(bar, &r) || MonitorFromWindow(bar, MONITOR_DEFAULTTONULL) != monitor) return false;
        const LONG edge = below ? info.rcWork.bottom : info.rcWork.top;
        return r.left <= home.left && r.right >= home.right && std::abs((below ? r.top : r.bottom) - edge) <= 2;
    };
    if (const HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr); fits(bar)) return bar;
    for (HWND bar = nullptr; (bar = FindWindowExW(nullptr, bar, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr;) {
        if (fits(bar)) return bar;
    }
    return nullptr;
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
    light_ = light_theme();
    backdrop_ = style_window(window_, light_, DWMSBT_TRANSIENTWINDOW);
    return true;
}

void Flyout::appear(const std::vector<FlyoutRow>& rows, bool linked, POINT anchor, bool activate) {
    if (closing_) destroy();
    anchor_ = anchor;
    const bool opening = !window_;
    if (opening && !create()) {
        destroy();
        return;
    }
    update(rows, linked, opening);
    if (!opening) {
        if (activate) SetForegroundWindow(window_);
        return;
    }
    slide_.set(animations_ ? 1.0f : 0.0f);
    place();
    take_picture();
    // Kept from the screen until it is painted and behind the taskbar: being shown and activated
    // puts it in front for a moment.
    const auto cloak = [this](BOOL on) { DwmSetWindowAttribute(window_, DWMWA_CLOAK, &on, sizeof(on)); };
    cloak(TRUE);
    ShowWindow(window_, activate ? SW_SHOW : SW_SHOWNOACTIVATE);
    if (activate) SetForegroundWindow(window_);
    if (!window_) return;
    place();
    InvalidateRect(window_, nullptr, FALSE);
    UpdateWindow(window_);
    DwmFlush();
    cloak(FALSE);
    slide_.aim(0, ticks(), ms(kOpenMs), Ease::arrive);
    animate();
}

void Flyout::show(const std::vector<FlyoutRow>& rows, bool linked, POINT anchor) {
    peeking_ = false;
    appear(rows, linked, anchor, true);
    if (window_) KillTimer(window_, kPeekTimer);
}

void Flyout::peek(const std::vector<FlyoutRow>& rows, bool linked, POINT anchor) {
    if (is_open() && !peeking_) return update(rows, linked);  // opened by hand: it stays
    appear(rows, linked, anchor, false);
    if (!window_) return;
    peeking_ = true;
    SetTimer(window_, kPeekTimer, kPeekMs, nullptr);
}

void Flyout::update(const std::vector<FlyoutRow>& rows, bool linked, bool opening) {
    if (!window_) return;
    const auto now = ticks();
    const int chips_before = chips();
    const bool footer_before = footer();
    strings_ = callbacks_.text();
    bool relayout = rows.size() != rows_.size() || footer() != footer_before || linked != linked_ || chips() != chips_before;
    for (std::size_t i = 0; !relayout && i < rows.size(); ++i) {
        relayout = rows[i].id != rows_[i].data.id || rows[i].kind != rows_[i].data.kind ||
                   rows[i].choices.size() != rows_[i].data.choices.size();
    }
    if (relayout) {
        const bool first = rows_.empty();
        // Switching between linked and per monitor glides from the old average.
        float average = 0;
        int counted = 0;
        for (const Row& row : rows_) {
            if (row.data.kind != FlyoutRow::Kind::brightness) continue;
            average += row.shown.at(now);
            ++counted;
        }
        if (counted) average /= static_cast<float>(counted);
        std::vector<Row> next(rows.size());
        shapes_.clear();
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const auto kind = rows[i].kind;
            const bool last = i > 0 && kind != FlyoutRow::Kind::brightness &&
                              (i + 1 == rows.size() || rows[i + 1].kind == FlyoutRow::Kind::brightness);
            shapes_.push_back({kind == FlyoutRow::Kind::brightness ? RowShape::Kind::monitor
                               : kind == FlyoutRow::Kind::choices  ? RowShape::Kind::choices : RowShape::Kind::slider,
                               static_cast<int>(rows[i].choices.size()), last});
        }
        for (std::size_t i = 0; i < rows.size(); ++i) {
            float from = first ? static_cast<float>(rows[i].percent) : average;
            const auto place = static_cast<float>(row_rect(shapes_, static_cast<int>(i)).top);
            next[i].top.set(place);
            next[i].in.set(first ? 1.0f : 0.0f);
            // A row that stays keeps what it showed and glides from where it was.
            for (const Row& row : rows_) {
                if (row.data.id != rows[i].id || row.data.kind != rows[i].kind) continue;
                from = row.shown.at(now);
                next[i].top.set(row.top.at(now));
                next[i].in.set(1);
            }
            next[i].top.aim(place, now, ms(kValueMs));
            next[i].in.aim(1, now, ms(kValueMs));
            if (rows[i].kind != FlyoutRow::Kind::brightness) from = static_cast<float>(rows[i].percent);
            next[i].shown.set(from);
        }
        carry_ = {};
        const bool pairing = focus_ >= pair_control(0);
        const bool sliding = focus_ >= 0 && focus_ < static_cast<int>(rows_.size()) && rows_[focus_].data.kind == FlyoutRow::Kind::brightness;
        std::wstring focused;
        if (focus_ >= header_control(0) && focus_ < header_control(static_cast<int>(rows_.size()))) focused = rows_[focus_ - header_control(0)].data.id;
        if (pairing && focus_ < pair_control(static_cast<int>(rows_.size()))) focused = rows_[focus_ - pair_control(0)].data.id;
        if (sliding) focused = rows_[focus_].data.id;
        rows_ = std::move(next);
        const auto height = static_cast<float>(full_height());
        // Cards may have come or gone while it was closed: then it opens at its new height.
        if (first || opening || !slide_.done(now)) height_.set(height);
        else height_.aim(height, now, ms(kValueMs));
        hovered_ = pressed_ = dragging_ = -1;
        // The keyboard stays with the monitor whose card has just opened or closed.
        focus_ = -1;
        for (std::size_t i = 0; i < rows.size() && !focused.empty(); ++i) {
            if (rows[i].id == focused && rows[i].kind == FlyoutRow::Kind::brightness) focus_ = sliding ? static_cast<int>(i) : pairing ? pair_control(static_cast<int>(i)) : header_control(static_cast<int>(i));
        }
        for (std::size_t i = 0; i < rows.size() && pairing && focus_ < 0; ++i) {  // it went into the shared card
            if (rows[i].pair == FlyoutRow::Pair::joined) focus_ = pair_control(static_cast<int>(i));
        }
    } else if (opening) {
        height_.set(static_cast<float>(full_height()));  // the rows are the same, the window is new
    }
    linked_ = linked;
    if (drawer_open_ && !shown(5)) open_holds(false);
    mark_hold();
    for (std::size_t i = 0; i < rows.size(); ++i) {
        rows_[i].data = rows[i];
        // The row being dragged follows the pointer, not older readings.
        if (static_cast<int>(i) != dragging_) set_percent(static_cast<int>(i), rows[i].percent, ms(kValueMs));
    }
    place();
    if (canvas_.has_picture()) take_picture();
    animate();
}

void Flyout::set_percent(int row, int percent, std::uint32_t duration) {
    rows_[row].percent = percent;
    if (duration) rows_[row].shown.aim(static_cast<float>(percent), ticks(), duration);
    else rows_[row].shown.set(static_cast<float>(percent));
}

void Flyout::place() {
    const HMONITOR monitor = MonitorFromPoint(anchor_, MONITOR_DEFAULTTONEAREST);
    UINT x = 96, y = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &x, &y);
    dpi_ = x;
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);

    const auto now = ticks();
    const int width = MulDiv(flyout::kWidth, dpi_, 96);
    const int height = MulDiv(window_height(now), dpi_, 96);
    const int gap = MulDiv(kEdgeGap, dpi_, 96);
    // In the corner by the clock, where Windows opens its own panels; at the other end of the
    // taskbar when the icon is there (right-to-left Windows).
    const RECT& work = info.rcWork;
    const bool at_right = anchor_.x >= (work.left + work.right) / 2;
    const int left = at_right ? std::max<int>(work.left + gap, work.right - width - gap) : work.left + gap;
    below_ = anchor_.y > (work.top + work.bottom) / 2;
    const int top = below_ ? work.bottom - height - gap : work.top + gap;
    home_ = {left, top, left + width, top + height};
    const float hidden = slide_.at(now);
    if (const HWND bar = hidden > 0 ? taskbar_to_hide_behind(monitor, home_, below_) : nullptr) {
        const int moved = static_cast<int>(std::lround(hidden * static_cast<float>(height + gap)));
        shift_ = 0;
        SetWindowPos(window_, bar, left, below_ ? top + moved : top - moved, width, height, SWP_NOACTIVATE);
        return;
    }
    // Otherwise only the part past the edge exists.
    const Emerging at = emerge(top, height, below_ ? work.bottom : work.top, below_, hidden);
    shift_ = at.shift;
    SetWindowPos(window_, HWND_TOPMOST, left, at.top, width, at.height, SWP_NOACTIVATE);
    raise_shades();
}

void Flyout::frame() {
    const auto now = ticks();
    if (closing_ && slide_.done(now)) {
        destroy();
        return;
    }
    const bool sliding = !slide_.done(now);
    if (!sliding) canvas_.drop_picture();
    const bool growing = !height_.done(now) || !drawer_.done(now) || home_.bottom - home_.top != MulDiv(window_height(now), dpi_, 96);
    if (sliding || growing) place();
    else if (RECT at{}; GetWindowRect(window_, &at) && !EqualRect(&at, &home_) && !closing_) place();
    InvalidateRect(window_, nullptr, FALSE);
    if (sliding || growing) {
        UpdateWindow(window_);  // drawn at the size it has just been given
        KillTimer(window_, kFrameTimer);
        pace();
    } else if (!moving(now)) {
        KillTimer(window_, kFrameTimer);  // one last frame, then silence
    } else {
        SetTimer(window_, kFrameTimer, kFrameMs, nullptr);
    }
}

// A timer is too uneven for a whole window on the move: the slide goes from one screen refresh
// to the next.
void Flyout::pace() {
    if (pacing_) return;
    pacing_ = PostMessageW(window_, kSlideMessage, 0, 0) != FALSE;
}

bool Flyout::shown(int button) const {
    const bool wanted[kButtons] = {strings_.show_settings, strings_.show_link, strings_.show_theme,
                                   strings_.show_screens_off, strings_.show_undo, strings_.show_hold,
                                   strings_.show_focus, strings_.show_present, strings_.show_sound, strings_.show_night};
    return button < 0 || button >= kButtons || wanted[button];
}

bool Flyout::lit(int button) const {
    return (button == 1 && linked_) || (button == 5 && strings_.holding) || (button == 6 && strings_.focusing) ||
           (button == 7 && strings_.presenting) || (button == 8 && strings_.sounding) || (button == 9 && strings_.night_on);
}

bool Flyout::footer() const {
    for (int i = 0; i < kButtons; ++i) {
        if (shown(i)) return true;
    }
    return false;
}

bool Flyout::moving(std::uint64_t now) const {
    if (!slide_.done(now) || !height_.done(now) || !drawer_.done(now)) return true;
    for (int i = 0; i < holds(); ++i) {
        if (!hold_hover_[i].done(now) || !hold_fill_[i].done(now)) return true;
    }
    for (const Row& row : rows_) {
        if (!row.shown.done(now) || !row.hover.done(now) || !row.header.done(now) || !row.top.done(now) || !row.in.done(now)) return true;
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
    const auto now = ticks();
    if (!slide_.done(now)) pace();
    else if (moving(now)) SetTimer(window_, kFrameTimer, kFrameMs, nullptr);
}

void Flyout::theme_changed() {
    if (!window_) return;
    light_ = light_theme();
    backdrop_ = style_window(window_, light_, DWMSBT_TRANSIENTWINDOW);
    if (canvas_.has_picture()) take_picture();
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
    take_picture();
    slide_.aim(1, ticks(), kCloseMs, Ease::leave);
    animate();
}

void Flyout::destroy() {
    access_.detach();
    if (window_) {
        const HWND window = window_;
        window_ = nullptr;
        return_front(window);
        DestroyWindow(window);
    }
    rows_.clear();
    shapes_.clear();
    canvas_.release();
    for (Tween& tween : button_hover_) tween.set(0);
    drawer_.set(0);
    drawer_open_ = false;
    holds_.clear();
    hovered_ = pressed_ = dragging_ = focus_ = -1;
    closing_ = tracking_ = peeking_ = pacing_ = false;
    wheel_rest_ = 0;
}

void Flyout::take_picture() {
    if (!animations_) return;
    canvas_.take_picture({home_.right - home_.left, home_.bottom - home_.top}, dpi_, static_cast<float>(flyout::kWidth), strings_.rtl,
                         [this] { draw(); });
}

void Flyout::paint() {
    if (canvas_.has_picture()) return canvas_.show_picture(window_, shift_);
    canvas_.paint(window_, dpi_, static_cast<float>(flyout::kWidth), strings_.rtl, [this] { draw(); });
}

void Flyout::draw() {
    canvas_.clear(palette(light_, backdrop_).background);
    const auto now = ticks();
    // No monitor to show: the panel says so instead of standing empty.
    if (rows_.empty() && !strings_.none.empty()) {
        canvas_.text(strings_.none,
                     D2D1::RectF(flyout::kPadding, flyout::kMargin, flyout::kWidth - flyout::kPadding,
                                 flyout::kMargin + flyout::kEmptyHeight),
                     Canvas::Font::caption, palette(light_, backdrop_).secondary, Canvas::Align::center);
    }
    if (!carry_.on && now >= settled_at_) lifted_.clear();
    std::vector<int> over;
    for (const int head : heads()) {
        const bool lifted = !lifted_.empty() && rows_[head].data.id == lifted_;
        for (int i = head; i < block_end(head); ++i) {
            if (shapes_[i].kind != RowShape::Kind::monitor) continue;
            if (lifted) over.push_back(i);
            else draw_card(i, now);
        }
    }
    draw_footer(now);
    for (const int i : over) draw_card(i, now);
}

float Flyout::top_at(int row, std::uint64_t now) const { return rows_[row].top.at(now); }

// A card reaches down to the next one, or to the end of the cards while the window grows.
float Flyout::card_bottom(int row, std::uint64_t now) const {
    if (!lifted_.empty()) {  // the next one may be anywhere now
        const Rect card = card_rect(shapes_, row);
        return top_at(row, now) + static_cast<float>(card.bottom - card.top);
    }
    for (int i = row + 1; i < rows(); ++i) {
        if (shapes_[i].kind == RowShape::Kind::monitor) return top_at(i, now) - flyout::kCardGap;
    }
    return card_rect(shapes_, row).bottom - (full_height() - height_.at(now));
}

void Flyout::draw_card(int index, std::uint64_t now) {
    const Palette colors = palette(light_, backdrop_);
    const float top = top_at(index, now), bottom = card_bottom(index, now);
    const auto card = D2D1::RectF(flyout::kMargin, top, static_cast<float>(flyout::kWidth - flyout::kMargin), bottom);
    auto back = colors.card;
    back.a += 0.05f * rows_[index].header.at(now);
    if (!lifted_.empty() && (carried(index))) {  // nothing shines through it
        auto solid = colors.background;
        solid.a = 1;
        canvas_.fill(card, 9, solid);
        back.a += 0.06f;
    }
    canvas_.fill(card, 9, back);
    canvas_.clip(card);
    if (bottom - top > flyout::kRowHeight + 1) {  // what opens under it lies a little deeper
        canvas_.clip(D2D1::RectF(card.left, top + flyout::kRowHeight, card.right, card.bottom));
        canvas_.fill(card, 9, D2D1::ColorF(0x000000, light_ ? 0.035f : 0.16f));
        canvas_.unclip();
    }
    draw_row(index, now);
    for (int i = index + 1; i < rows() && shapes_[i].kind != RowShape::Kind::monitor; ++i) {
        canvas_.fade(rows_[i].in.at(now));
        if (shapes_[i].kind == RowShape::Kind::choices) draw_choices(i, top_at(i, now) - row_rect(shapes_, i).top, now);
        else draw_row(i, now);
        canvas_.fade(1);
    }
    canvas_.unclip();
    if (focus_ == header_control(index)) canvas_.outline(card, 9, colors.text);
}

void Flyout::draw_choices(int index, float lift, std::uint64_t) {
    const Palette colors = palette(light_, backdrop_);
    const auto& choices = rows_[index].data.choices;
    for (int i = 0; i < static_cast<int>(choices.size()); ++i) {
        auto r = to_d2d(choice_rect(shapes_, index, i));
        r.top += lift;
        r.bottom += lift;
        const int control = choice_control(index, i);
        auto back = colors.hover;
        if (hovered_ == control) back.a *= 2.2f;
        const auto ink = choices[i].active ? D2D1::ColorF(0x1B1B1F) : colors.text;
        canvas_.fill(r, 7, choices[i].active ? colors.high : back);
        const float width = std::min(canvas_.text_width(choices[i].name, Canvas::Font::caption), r.right - r.left - 34);
        const float left = (r.left + r.right - width - 20) / 2;
        canvas_.glyph(choices[i].glyph, {left + 7, (r.top + r.bottom) / 2}, 13, ink);
        canvas_.text(choices[i].name, D2D1::RectF(left + 20, r.top, r.right - 4, r.bottom), Canvas::Font::caption, ink);
        if (focus_ == control) canvas_.outline(r, 7, colors.text);
    }
}

void Flyout::draw_row(int index, std::uint64_t now) {
    const Palette colors = palette(light_, backdrop_);
    const Row& row = rows_[index];
    const bool compact = shapes_[index].kind == RowShape::Kind::slider;
    const float shown = row.shown.at(now);
    const float level = std::clamp(shown / 100.0f, 0.0f, 1.0f);
    const float hover = row.hover.at(now);
    const float lift = top_at(index, now) - row_rect(shapes_, index).top;
    const float right = static_cast<float>(flyout::kWidth - flyout::kPadding);
    const std::wstring value = percent_text(static_cast<int>(std::lround(shown)));  // counts with the slider

    auto area = to_d2d(slider_rect(shapes_, index));
    area.top += lift;
    area.bottom += lift;
    const float middle = (area.top + area.bottom) / 2.0f;
    if (compact) {
        // One line: what it is, in words, the slider, the value.
        const wchar_t glyph = row.data.kind == FlyoutRow::Kind::volume ? L'\uE767' : row.data.kind == FlyoutRow::Kind::dimming ? L'\uEC8A' : L'\uE7A1';
        canvas_.glyph(glyph, {flyout::kPadding + 9.0f, middle}, 14, colors.secondary);
        canvas_.text(row.data.label, D2D1::RectF(flyout::kPadding + 26.0f, middle - 11,
                                                 flyout::kPadding + static_cast<float>(flyout::kCompactLabel), middle + 11),
                     Canvas::Font::caption, colors.secondary);
        canvas_.text(value, D2D1::RectF(right - 44, middle - 11, right, middle + 11), Canvas::Font::caption, colors.secondary,
                     Canvas::Align::trailing);
    } else {
        const float top = top_at(index, now), text_top = top + 10, text_bottom = top + 34;
        draw_level_sun(canvas_, {flyout::kPadding + 9.0f, (text_top + text_bottom) / 2}, level, colors);
        // Room for the arrow at the end of every card, so that the values stand in one column.
        const float value_right = right - 24;
        const bool pair = row.data.pair != FlyoutRow::Pair::none;
        const float label_left = flyout::kPadding + 28.0f, label_right = value_right - (pair ? 78 : 50);
        canvas_.text(row.data.label, D2D1::RectF(label_left, text_top, label_right, text_bottom), Canvas::Font::strong, colors.text);
        if (!row.data.range.empty()) {  // only where the name leaves room for it
            const float range_left = label_left + canvas_.text_width(row.data.label, Canvas::Font::strong) + 8;
            if (range_left + canvas_.text_width(row.data.range, Canvas::Font::caption) + 1 <= label_right) {
                canvas_.text(row.data.range, D2D1::RectF(range_left, text_top + 1, label_right, text_bottom + 1), Canvas::Font::caption, colors.secondary);
            }
        }
        canvas_.text(value, D2D1::RectF(value_right - 48, text_top, value_right, text_bottom), Canvas::Font::text, colors.secondary,
                     Canvas::Align::trailing);
        if (pair) {
            auto r = to_d2d(pair_rect(shapes_, index));
            r.top += lift;
            r.bottom += lift;
            const int control = pair_control(index);
            const bool marked = row.data.pair == FlyoutRow::Pair::marked, joined = row.data.pair == FlyoutRow::Pair::joined;
            const bool lit = marked || joined;
            if (lit) canvas_.fill(r, 7, hovered_ == control ? colors.sun : colors.high);
            else if (hovered_ == control) canvas_.fill(r, 7, colors.hover);
            canvas_.glyph(kLinkGlyph[0], {(r.left + r.right) / 2, (r.top + r.bottom) / 2}, 14,
                          lit ? D2D1::ColorF(0x1B1B1F) : colors.secondary);
            if (focus_ == control) canvas_.outline(r, 7, colors.text);
        }
        if (row.data.expandable) {
            canvas_.glyph(row.data.expanded ? L'\uE70E' : L'\uE70D', {right - 7, (text_top + text_bottom) / 2},
                          11 + row.header.at(now), row.data.expanded ? colors.high : colors.secondary);
        }
    }

    const float from = static_cast<float>(thumb_x(0, compact)), to = static_cast<float>(thumb_x(100, compact));
    draw_level_slider(canvas_, {from, to, middle, level, compact ? 4.0f : 6.0f,
                                static_cast<float>(flyout::kThumbRadius) - (compact ? 2.0f : 0.0f), hover, dragging_ == index}, colors);
    if (focus_ == index) canvas_.outline(area, 8, colors.text);
}

void Flyout::draw_footer(std::uint64_t now) {
    const Palette colors = palette(light_, backdrop_);
    // The footer follows the animated height, so it never jumps.
    const int lift = full_height() - static_cast<int>(std::lround(height_.at(now)));
    const float drawer = drawer_.at(now), open = drawer_height() ? std::clamp(drawer / static_cast<float>(drawer_height()), 0.0f, 1.0f) : 0.0f;
    const auto button_rect = [&](int i) {
        Rect r = resting_bounds(i);
        const int down = (i < kButtons ? static_cast<int>(std::lround(drawer)) : 0) - lift;
        r.top += down;
        r.bottom += down;
        return r;
    };

    if (footer()) {
        const float strip = static_cast<float>(full_height() - flyout::kFooterHeight - lift);
        // Longer than it is: while the window grows it may be a frame ahead of its contents.
        canvas_.fill(D2D1::RectF(0, strip, static_cast<float>(flyout::kWidth), strip + drawer + 2 * flyout::kFooterHeight), 0,
                     D2D1::ColorF(0x000000, light_ ? 0.04f : 0.2f));
        if (drawer > 0) draw_drawer(strip, open, now);
    }

    // Saved profiles above it, by name: the one in use is filled.
    for (int i = 0; i < chips(); ++i) {
        const FlyoutChip& chip = strings_.profiles[i];
        const Rect r = button_rect(kButtons + i);
        const float hover = button_hover_[kButtons + i].at(now);
        const float shrink = pressed_ == rows() + kButtons + i && hovered_ == pressed_ ? 2.0f : 0.0f;
        const auto shape = D2D1::RectF(r.left + shrink, r.top + shrink, r.right - shrink, r.bottom - shrink);
        const float round = 8;
        auto back = colors.hover;
        back.a *= 1.0f + 1.4f * hover;
        canvas_.fill(shape, round, chip.active ? mix(colors.high, colors.sun, hover) : back);
        const auto ink = chip.active ? D2D1::ColorF(0x1B1B1F) : colors.text;
        const float words = std::min(canvas_.text_width(chip.name, Canvas::Font::caption), shape.right - shape.left - 36);
        const float left = (shape.left + shape.right - words - 22) / 2;
        canvas_.glyph(chip.glyph, {left + 8, (r.top + r.bottom) / 2.0f}, 14.0f, ink);
        canvas_.text(chip.name, D2D1::RectF(left + 22, shape.top, shape.right - 4, shape.bottom), Canvas::Font::caption, ink);
        if (focus_ == rows() + kButtons + i) canvas_.outline(shape, round, colors.text);
    }

    // The settings at the end of the footer, the others at its start.
    // The theme button shows what is on now: a sun in light mode, a moon in dark mode.
    const wchar_t* const glyphs[kButtons] = {kSettingsGlyph, kLinkGlyph, light_ ? L"\uE706" : L"\uE708", L"\uE7E8", L"\uE7A7",
                                             L"\uE769",      L"\uE7B3",  L"\uE786",                          L"\uE767", L"\uF08C"};
    for (int i = 0; i < kButtons; ++i) {
        if (!shown(i)) continue;
        const Rect r = button_rect(i);
        const float hover = button_hover_[i].at(now);
        const bool active = lit(i);
        const float shrink = pressed_ == rows() + i && hovered_ == pressed_ ? 2.0f : 0.0f;
        const auto shape = D2D1::RectF(r.left + shrink, r.top + shrink, r.right - shrink, r.bottom - shrink);
        auto back = colors.hover;
        back.a *= 1.0f + 1.4f * hover;
        canvas_.fill(shape, 8, active ? mix(colors.high, colors.sun, hover) : back);

        canvas_.text(glyphs[i], to_d2d(r), Canvas::Font::icon, active ? D2D1::ColorF(0x1B1B1F) : colors.text, Canvas::Align::center);
        if (i == 0 && !strings_.update.empty()) canvas_.circle({r.right - 9.0f, r.top + 9.0f}, 4, colors.high);
        if (i == 5 && open > 0) {  // the drawer belongs to it
            auto edge = colors.high;
            edge.a *= open;
            canvas_.outline(shape, 8, edge);
        }
        if (focus_ == rows() + i) canvas_.outline(shape, 8, colors.text);
    }

    // Says what the pointed button does, in a bubble above it.
    const auto is_button = [&](int control) { return control >= rows() && control < rows() + buttons(); };
    int button = is_button(hovered_) ? hovered_ - rows() : is_button(focus_) ? focus_ - rows() : -1;
    if (button == 5 && drawer_open_) button = -1;  // the drawer has a title
    if (button >= kButtons) {  // a profile shows its name itself, unless it is cut short
        const Rect r = button_rect(button);
        if (canvas_.text_width(button_name(button), Canvas::Font::caption) <= r.right - r.left - 26) button = -1;
    }
    if (button >= 0) draw_hint(button_rect(button), button_name(button));
    else if (const int pointed = std::max(hovered_, focus_); pointed >= pair_control(0) && pointed < pair_control(rows())) {
        draw_hint(pair_rect(shapes_, pointed - pair_control(0)), pair_name(pointed - pair_control(0)));
    }
}

std::wstring Flyout::pair_name(int row) const {
    const auto pair = rows_[row].data.pair;
    return pair == FlyoutRow::Pair::joined ? strings_.pair_split : pair == FlyoutRow::Pair::marked ? strings_.pair_next : strings_.pair_join;
}

std::wstring Flyout::button_name(int button) const {
    if (button == 0) return strings_.settings + (strings_.update.empty() ? L"" : L"  \u00B7  " + strings_.update);
    if (button == 1) return linked_ ? strings_.each_monitor : strings_.one_slider;
    if (button == 2) return strings_.theme;
    if (button == 3) return strings_.screens_off;
    if (button == 4) return strings_.undo;
    if (button == 5) return strings_.hold;
    if (button == 6) return strings_.focus;
    if (button == 7) return strings_.present;
    if (button == 8) return strings_.sound;
    if (button == 9) return strings_.night;
    return strings_.profiles[button - kButtons].name;
}

std::vector<AccessNode> Flyout::access_nodes() const {
    std::vector<AccessNode> nodes;
    if (!window_) return nodes;
    const auto pixels = [&](const Rect& r) {
        const int left = strings_.rtl ? flyout::kWidth - r.right : r.left, right = strings_.rtl ? flyout::kWidth - r.left : r.right;
        return RECT{MulDiv(left, dpi_, 96), MulDiv(r.top, dpi_, 96), MulDiv(right, dpi_, 96), MulDiv(r.bottom, dpi_, 96)};
    };
    // The line that stands in for the cards is read out like them.
    if (rows_.empty() && !strings_.none.empty()) {
        nodes.push_back({L"none", strings_.none, UIA_TextControlTypeId,
                         pixels({flyout::kPadding, flyout::kMargin, flyout::kWidth - flyout::kPadding,
                                 flyout::kMargin + flyout::kEmptyHeight})});
    }
    for (int i = 0; i < rows(); ++i) {
        const FlyoutRow& row = rows_[i].data;
        if (row.kind == FlyoutRow::Kind::choices) {
            for (int c = 0; c < static_cast<int>(row.choices.size()); ++c) {
                AccessNode choice{L"choice:" + std::to_wstring(choice_control(i, c) - rows()), row.label + L": " + row.choices[c].name,
                                  UIA_ButtonControlTypeId, pixels(choice_rect(shapes_, i, c))};
                choice.invokable = true;
                choice.toggled = row.choices[c].active;
                nodes.push_back(std::move(choice));
            }
            continue;
        }
        // A further slider says which monitor it belongs to.
        std::wstring name = row.label;
        for (int above = i; above >= 0; --above) {
            if (above != i && rows_[above].data.kind == FlyoutRow::Kind::brightness) {
                name = rows_[above].data.label + L": " + name;
                break;
            }
            if (rows_[above].data.kind == FlyoutRow::Kind::brightness) break;
        }
        if (!row.range.empty()) name += L", " + row.range;
        AccessNode slider{L"row:" + std::to_wstring(i), name, UIA_SliderControlTypeId, pixels(slider_rect(shapes_, i))};
        slider.range = rows_[i].percent;
        slider.focused = focus_ == i;
        nodes.push_back(std::move(slider));
        if (row.pair != FlyoutRow::Pair::none) {
            AccessNode pair{L"pair:" + std::to_wstring(i), row.label + L": " + pair_name(i), UIA_CheckBoxControlTypeId, pixels(pair_rect(shapes_, i))};
            pair.toggled = row.pair != FlyoutRow::Pair::free;
            pair.focused = focus_ == pair_control(i);
            nodes.push_back(std::move(pair));
        }
        if (!row.expandable) continue;
        AccessNode more{L"more:" + std::to_wstring(i), row.label,
                        UIA_CheckBoxControlTypeId, pixels(header_rect(shapes_, i))};
        more.toggled = row.expanded;
        nodes.push_back(std::move(more));
    }
    for (int i = 0; drawer_open_ && i < holds(); ++i) {
        AccessNode option{L"hold:" + std::to_wstring(i), strings_.hold_options[holds_[i]], UIA_ButtonControlTypeId, pixels(hold_rect(i))};
        option.invokable = true;
        option.focused = focus_ == hold_control(i);
        option.toggled = strings_.holding && holds_[i] == strings_.hold_choice;
        nodes.push_back(std::move(option));
    }
    for (int i = 0; i < buttons(); ++i) {
        if (!shown(i)) continue;
        AccessNode button{L"button:" + std::to_wstring(i), button_name(i), UIA_ButtonControlTypeId, pixels(button_bounds(i))};
        button.invokable = true;
        button.focused = focus_ == rows() + i;
        if (i >= 5 && i < 9) button.toggled = lit(i);  // the night light says what it would do
        if (i >= kButtons) button.toggled = strings_.profiles[i - kButtons].active;
        nodes.push_back(std::move(button));
    }
    return nodes;
}

void Flyout::access_invoke(const std::wstring& id) {
    const int number = static_cast<int>(std::wcstol(id.c_str() + id.find(L':') + 1, nullptr, 10));
    // Some of them close the panel, and a screen reader must not wait for that.
    if (id.starts_with(L"button:") && number >= 0 && number < buttons()) PostMessageW(window_, kPressMessage, number, 0);
    if (id.starts_with(L"choice:")) press(number);
    if (id.starts_with(L"hold:")) choose_hold(number);
    if (id.starts_with(L"more:") && number >= 0 && number < rows()) press(buttons() + number);
    if (id.starts_with(L"pair:") && number >= 0 && number < rows()) press(pair_control(number) - rows());
}

void Flyout::draw_hint(Rect r, const std::wstring& hint) {
    const Palette colors = palette(light_, backdrop_);
    const float width = std::min(canvas_.text_width(hint, Canvas::Font::caption) + 18.0f, flyout::kWidth - 16.0f);
    const float left = std::clamp((r.left + r.right) / 2.0f - width / 2, 8.0f, flyout::kWidth - 8.0f - width);
    const float bottom = r.top < 30 ? r.bottom + 27.0f : r.top - 3.0f;  // under it where there is no room above
    const auto bubble = D2D1::RectF(left, bottom - 24, left + width, bottom);
    canvas_.fill(bubble, 6, light_ ? D2D1::ColorF(0xFFFFFF) : D2D1::ColorF(0x34343C));
    canvas_.outline(bubble, 6, colors.track, 1);
    canvas_.text(hint, bubble, Canvas::Font::caption, colors.text, Canvas::Align::center);
}

int Flyout::window_height(std::uint64_t now) const {
    return static_cast<int>(std::lround(height_.at(now) + drawer_.at(now)));
}

// Two beside each other; going on, when it is there, has the last line for itself, so that it
// comes and goes without moving the others.
int Flyout::drawer_height() const { return holds_.empty() ? 0 : kDrawerTitle + (holds() + 1) / 2 * (flyout::kChoiceHeight + flyout::kChoiceGap); }

Rect Flyout::hold_rect(int index) const {
    const int wide = flyout::kWidth - 2 * flyout::kMargin, half = (wide - flyout::kChoiceGap) / 2;
    const bool whole = holds() % 2 && index + 1 == holds();
    const int left = flyout::kMargin + index % 2 * (half + flyout::kChoiceGap);
    const int top = full_height() - flyout::kFooterHeight + kDrawerTitle + index / 2 * (flyout::kChoiceHeight + flyout::kChoiceGap);
    return {left, top, left + (whole ? wide : half), top + flyout::kChoiceHeight};
}

void Flyout::open_holds(bool open) {
    if (open == drawer_open_) return;
    KillTimer(window_, kDrawerTimer);
    drawer_open_ = open;
    if (open) {
        list_holds();
        for (Tween& tween : hold_hover_) tween.set(0);
        for (int i = 0; i < holds(); ++i) hold_fill_[i].set(strings_.holding && holds_[i] == strings_.hold_choice ? 1.0f : 0.0f);
    } else {
        if (hovered_ >= hold_control(0)) hovered_ = -1;
        if (focus_ >= hold_control(0)) focus_ = rows() + 5;
    }
    drawer_.aim(open ? static_cast<float>(drawer_height()) : 0.0f, ticks(), ms(kValueMs));
    if (!animations_) place();
    animate();
}

void Flyout::list_holds() {
    holds_.clear();
    const int count = std::min(static_cast<int>(strings_.hold_options.size()), kMostHolds);
    for (int i = 1; i < count; ++i) holds_.push_back(i);
    if (strings_.holding && count) holds_.push_back(0);
}

void Flyout::choose_hold(int index) {
    if (!drawer_open_ || index < 0 || index >= holds() || !callbacks_.hold) return;
    callbacks_.hold(holds_[index]);
    if (!window_) return;
    SetTimer(window_, kDrawerTimer, kChosenMs, nullptr);
}

void Flyout::mark_hold() {
    if (!drawer_open_) return;
    const int before = holds();
    list_holds();
    if (holds() != before) {
        const int last = std::max(before, holds()) - 1;  // the one that came or went
        hold_hover_[last].set(0);
        hold_fill_[last].set(0);
        if (hovered_ == hold_control(last)) hovered_ = -1;
        if (focus_ == hold_control(last)) focus_ = hold_control(0);
        drawer_.aim(static_cast<float>(drawer_height()), ticks(), ms(kValueMs));
    }
    for (int i = 0; i < holds(); ++i) hold_fill_[i].aim(strings_.holding && holds_[i] == strings_.hold_choice ? 1.0f : 0.0f, ticks(), ms(kHoverMs));
}

void Flyout::draw_drawer(float top, float open, std::uint64_t now) {
    const Palette colors = palette(light_, backdrop_);
    const float full = static_cast<float>(drawer_height());
    canvas_.clip(D2D1::RectF(0, top, static_cast<float>(flyout::kWidth), top + full * open));
    canvas_.fade(open);
    const float shift = top - static_cast<float>(full_height() - flyout::kFooterHeight) - (1 - open) * 14;  // comes up with the footer
    canvas_.text(strings_.hold_title, D2D1::RectF(flyout::kMargin + 4.0f, top + 6 - (1 - open) * 14, static_cast<float>(flyout::kWidth - flyout::kMargin), top + kDrawerTitle - 2 - (1 - open) * 14),
                 Canvas::Font::caption, colors.secondary);
    for (int i = 0; i < holds(); ++i) {
        const int control = hold_control(i);
        const float shrink = pressed_ == control && hovered_ == control ? 2.0f : 0.0f;
        auto r = to_d2d(hold_rect(i));
        r = D2D1::RectF(r.left + shrink, r.top + shift + shrink, r.right - shrink, r.bottom + shift - shrink);
        const float fill = hold_fill_[i].at(now);
        auto back = colors.hover;
        back.a *= 1.0f + 1.4f * hold_hover_[i].at(now);
        canvas_.fill(r, 7, mix(back, colors.high, fill));
        canvas_.text(strings_.hold_options[holds_[i]], D2D1::RectF(r.left + 6, r.top, r.right - 6, r.bottom), Canvas::Font::caption,
                     fill > 0.5f ? D2D1::ColorF(0x1B1B1F) : colors.text, Canvas::Align::center);
        if (focus_ == control) canvas_.outline(r, 7, colors.text);
    }
    canvas_.fade(1);
    canvas_.unclip();
}

Rect Flyout::button_bounds(int button) const {
    Rect r = resting_bounds(button);
    if (drawer_open_ && button < kButtons && shown(button)) {
        r.top += drawer_height();
        r.bottom += drawer_height();
    }
    return r;
}

Rect Flyout::resting_bounds(int button) const {
    if (button >= kButtons) return profile_rect(shapes_, chips(), button - kButtons);
    if (!shown(button)) return {};
    if (button == 0) return footer_button_rect(shapes_, chips(), 0, true);
    int slot = 0, count = 0;
    for (const int one : kFromStart) count += shown(one);
    for (const int before : kFromStart) {
        if (before == button) break;
        slot += shown(before);
    }
    return footer_button_rect(shapes_, chips(), slot, false, count);
}

POINT Flyout::to_dips(LPARAM lparam) const {
    const int x = MulDiv(GET_X_LPARAM(lparam), 96, dpi_);
    return {strings_.rtl ? flyout::kWidth - x : x, MulDiv(GET_Y_LPARAM(lparam), 96, dpi_)};
}

int Flyout::control_at(POINT p) const {
    for (int i = 0; drawer_open_ && i < holds(); ++i) {
        if (hold_rect(i).contains(p.x, p.y)) return hold_control(i);
    }
    for (int i = 0; i < buttons(); ++i) {
        if (button_bounds(i).contains(p.x, p.y)) return rows() + i;
    }
    for (int i = 0; i < rows(); ++i) {
        if (shapes_[i].kind == RowShape::Kind::choices) {
            for (int c = 0; c < shapes_[i].count && c < kMostChoices; ++c) {
                if (choice_rect(shapes_, i, c).contains(p.x, p.y)) return choice_control(i, c);
            }
            continue;
        }
        if (rows_[i].data.pair != FlyoutRow::Pair::none && pair_rect(shapes_, i).contains(p.x, p.y)) return pair_control(i);
        if (rows_[i].data.expandable && header_rect(shapes_, i).contains(p.x, p.y)) return header_control(i);
        if (slider_rect(shapes_, i).contains(p.x, p.y)) return i;
    }
    return -1;
}

std::vector<int> Flyout::heads() const {
    std::vector<int> found;
    for (int i = 0; i < rows(); ++i) {
        if (shapes_[i].kind == RowShape::Kind::monitor && !rows_[i].data.inside) found.push_back(i);
    }
    return found;
}

bool Flyout::carried(int row) const {
    for (const int head : heads()) {
        if (row >= head && row < block_end(head)) return rows_[head].data.id == lifted_;
    }
    return false;
}

int Flyout::block_end(int head) const {
    int end = head + 1;
    while (end < rows() && (shapes_[end].kind != RowShape::Kind::monitor || rows_[end].data.inside)) ++end;
    return end;
}

void Flyout::grab(POINT p) {
    carry_ = {};
    if (!strings_.movable || heads().size() < 2) return;
    for (const int head : heads()) {
        const bool pair = rows_[head].data.pair != FlyoutRow::Pair::none && pair_rect(shapes_, head).contains(p.x, p.y);
        if (!pair && header_rect(shapes_, head).contains(p.x, p.y)) carry_ = {head, p.y, 0, false};
    }
}

// The card follows the pointer, the others make room.
void Flyout::carry(int moved) {
    constexpr int kMeant = 6;
    if (!carry_.on && std::abs(moved) < kMeant) return;
    const auto now = ticks();
    const std::vector<int> all = heads();
    std::vector<int> heights;
    int from = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
        heights.push_back(row_rect(shapes_, block_end(all[i]) - 1).bottom - row_rect(shapes_, all[i]).top);
        if (all[i] == carry_.head) from = static_cast<int>(i);
    }
    const bool first = !carry_.on;
    carry_.on = true;
    lifted_ = rows_[carry_.head].data.id;
    const int start = row_rect(shapes_, carry_.head).top;
    const int most = row_rect(shapes_, rows() - 1).bottom - heights[from] - start;
    moved = std::clamp(moved, flyout::kMargin - start, most);
    const Carried way = carry_card(heights, from, moved);
    for (std::size_t i = 0; i < all.size(); ++i) {
        for (int row = all[i]; row < block_end(all[i]); ++row) {
            const int home = row_rect(shapes_, row).top;
            if (static_cast<int>(i) == from) rows_[row].top.set(static_cast<float>(home + moved));
            else if (first || way.place != carry_.place) {
                rows_[row].top.aim(static_cast<float>(home + way.tops[i] - row_rect(shapes_, all[i]).top), now, ms(kValueMs));
            }
        }
    }
    carry_.place = way.place;
    SetCursor(LoadCursorW(nullptr, IDC_SIZENS));
    animate();
}

void Flyout::drop() {
    const Carry carried = std::exchange(carry_, {});
    const auto now = ticks();
    settled_at_ = now + ms(kValueMs);
    std::vector<std::wstring> ids;
    int from = 0;
    for (const int head : heads()) {
        if (head == carried.head) from = static_cast<int>(ids.size());
        ids.push_back(rows_[head].data.id);
    }
    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    if (carried.place != from && callbacks_.order) {
        const std::wstring id = ids[from];
        ids.erase(ids.begin() + from);
        ids.insert(ids.begin() + carried.place, id);
        callbacks_.order(ids);  // comes back with the rows in their new places
    } else {
        for (int row = 0; row < rows(); ++row) rows_[row].top.aim(static_cast<float>(row_rect(shapes_, row).top), now, ms(kValueMs));
    }
    animate();
}

void Flyout::move_card(int direction) {
    if (!strings_.movable || !callbacks_.order || focus_ < 0) return;
    int row = focus_ < rows() ? focus_ : focus_ >= pair_control(0) ? focus_ - pair_control(0) : focus_ - header_control(0);
    if (row < 0 || row >= rows()) return;
    std::vector<std::wstring> ids;
    int from = 0;
    for (const int head : heads()) {
        if (row >= head) from = static_cast<int>(ids.size());
        ids.push_back(rows_[head].data.id);
    }
    const int to = from + direction;
    if (to < 0 || to >= static_cast<int>(ids.size())) return;
    std::swap(ids[from], ids[to]);
    lifted_ = ids[to];
    settled_at_ = ticks() + ms(kValueMs);
    callbacks_.order(ids);
}

void Flyout::hover(int control) {
    if (control == hovered_) return;
    const auto now = ticks();
    const auto aim = [&](int which, float value) {
        if (which >= 0 && which < rows()) rows_[which].hover.aim(value, now, ms(kHoverMs));
        else if (which >= rows() && which < rows() + buttons()) button_hover_[which - rows()].aim(value, now, ms(kHoverMs));
        else if (which >= header_control(0) && which < header_control(rows())) rows_[which - header_control(0)].header.aim(value, now, ms(kHoverMs));
        else if (which >= hold_control(0) && which < hold_control(holds())) hold_hover_[which - hold_control(0)].aim(value, now, ms(kHoverMs));
    };
    aim(hovered_, 0);
    hovered_ = control;
    aim(hovered_, 1);
    animate();
}

// While a button is held only that one answers to the pointer.
void Flyout::point_at(POINT p) {
    const int control = control_at(p);
    hover(pressed_ >= 0 && control != pressed_ ? -1 : control);
}

void Flyout::track_pointer() {
    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
    tracking_ = TrackMouseEvent(&track) != FALSE;
}

void Flyout::move_slider(int row, int percent, std::uint32_t duration) {
    percent = std::clamp(percent, 0, 100);
    if (row < 0 || row >= rows() || shapes_[row].kind == RowShape::Kind::choices || rows_[row].percent == percent) return;
    set_percent(row, percent, duration);
    animate();
    if (callbacks_.level) callbacks_.level(rows_[row].data, percent);
}

// As seen from the top: every slider, then its card's arrow and buttons, then the footer.
std::vector<int> Flyout::tab_order() const {
    std::vector<int> order;
    for (int i = 0; i < rows(); ++i) {
        for (int c = 0; c < shapes_[i].count && shapes_[i].kind == RowShape::Kind::choices; ++c) order.push_back(choice_control(i, c));
        if (shapes_[i].kind == RowShape::Kind::choices) continue;
        order.push_back(i);
        if (rows_[i].data.pair != FlyoutRow::Pair::none) order.push_back(pair_control(i));
        if (rows_[i].data.expandable) order.push_back(header_control(i));
    }
    for (int i = kButtons; i < buttons(); ++i) order.push_back(rows() + i);
    for (int i = 0; drawer_open_ && i < holds(); ++i) order.push_back(hold_control(i));
    for (const int i : kFromStart) {
        if (shown(i)) order.push_back(rows() + i);
    }
    if (shown(0)) order.push_back(rows());
    return order;
}

void Flyout::press(int button) {
    if (button == 0 && callbacks_.settings) callbacks_.settings();
    if (button == 1 && callbacks_.link) callbacks_.link();
    if (button == 2 && callbacks_.theme) callbacks_.theme();
    if (button == 3 && callbacks_.screens_off) callbacks_.screens_off();
    if (button == 4 && callbacks_.undo) callbacks_.undo();
    if (button == 6 && callbacks_.focus) callbacks_.focus();
    if (button == 7 && callbacks_.present) callbacks_.present();
    if (button == 8 && callbacks_.sound) callbacks_.sound();
    if (button == 9 && callbacks_.night) callbacks_.night();
    if (button == 5) return open_holds(!drawer_open_);
    if (const int option = button + rows() - hold_control(0); option >= 0) return choose_hold(option);
    if (button >= kButtons && button < buttons() && callbacks_.profile) callbacks_.profile(button - kButtons);
    if (const int row = button + rows() - pair_control(0); row >= 0) {
        if (row < rows() && callbacks_.pair) {
            const std::wstring id = rows_[row].data.id;  // the rows are replaced meanwhile
            callbacks_.pair(id);
        }
        return;
    }
    // Past the buttons come the cards' headers, then the buttons inside them.
    if (const int choice = button + rows() - choice_control(0, 0); choice >= 0 && callbacks_.choose) {
        const int row = choice / kMostChoices;
        if (row < rows() && choice % kMostChoices < static_cast<int>(rows_[row].data.choices.size())) {
            const std::wstring id = rows_[row].data.id;  // the rows are replaced meanwhile
            callbacks_.choose(id, choice % kMostChoices);
        }
        return;
    }
    if (button >= buttons() && button - buttons() < rows() && callbacks_.expand) {
        const std::wstring id = rows_[button - buttons()].data.id;  // the rows are replaced meanwhile
        callbacks_.expand(id);
    }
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
    case WM_GETOBJECT:
        if (const auto answered = access_.answer(window_, wparam, lparam, L"Monilux",
                {[this] { return access_nodes(); }, [this](const std::wstring& id) { access_invoke(id); },
                 [this](const std::wstring& id, int value) {
                     move_slider(static_cast<int>(std::wcstol(id.c_str() + id.find(L':') + 1, nullptr, 10)), value, ms(kHoverMs));
                 },
                 {}})) {
            return *answered;
        }
        return DefWindowProcW(window_, message, wparam, lparam);
    case WM_NCCALCSIZE:
        return 0;
    case WM_TIMER: {
        if (wparam == kPeekTimer) {
            KillTimer(window_, kPeekTimer);
            if (peeking_) close();
            return 0;
        }
        if (wparam == kDrawerTimer) {
            KillTimer(window_, kDrawerTimer);
            open_holds(false);
            return 0;
        }
        frame();
        return 0;
    }
    case kPressMessage:
        if (static_cast<int>(wparam) < buttons()) press(static_cast<int>(wparam));
        return 0;
    case kSlideMessage:
        pacing_ = false;
        if (FAILED(DwmFlush())) Sleep(kFrameMs);
        frame();
        return 0;
    case WM_ACTIVATE:
        // Destroying a window inside its own activation change is unsafe: close afterwards.
        if (LOWORD(wparam) == WA_INACTIVE) PostMessageW(window_, WM_CLOSE, 0, 0);
        else peeking_ = false;  // used: from now on it stays like one opened by hand
        return 0;
    case WM_CLOSE:
        close();
        return 0;
    case WM_LBUTTONDOWN: {
        if (closing_) return 0;
        const POINT p = to_dips(lparam);
        pressed_ = control_at(p);
        grab(p);
        SetCapture(window_);  // the release is wanted wherever it happens
        if (pressed_ >= 0 && pressed_ < rows()) {
            dragging_ = pressed_;
            move_slider(dragging_, percent_at(p.x, shapes_[dragging_].kind == RowShape::Kind::slider), ms(kHoverMs));  // glide to a clicked position
        }
        animate();
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (closing_) return 0;
        const POINT p = to_dips(lparam);
        if (peeking_) SetTimer(window_, kPeekTimer, kPeekMs, nullptr);  // not from under the pointer
        if (!tracking_) track_pointer();
        if (dragging_ >= 0) move_slider(dragging_, percent_at(p.x, shapes_[dragging_].kind == RowShape::Kind::slider), 0);  // stays under the pointer
        else if (carry_.head >= 0 && GetCapture() == window_ && (carry_.on || std::abs(p.y - carry_.from_y) > 0)) carry(p.y - carry_.from_y);
        else point_at(p);
        return 0;
    }
    case WM_MOUSELEAVE:
        tracking_ = false;
        if (dragging_ < 0) hover(-1);
        return 0;
    case WM_LBUTTONUP: {
        const int pressed = pressed_;
        const POINT p = to_dips(lparam);
        const Carry carried = std::exchange(carry_, {});  // letting go of the pointer would put it back
        if (GetCapture() == window_) ReleaseCapture();
        if (closing_) return 0;
        if (carried.on) {
            carry_ = carried;
            drop();
            return 0;
        }
        point_at(p);
        track_pointer();  // says at once if the pointer is no longer over the window
        if (pressed >= rows() && control_at(p) == pressed) press(pressed - rows());
        animate();
        return 0;
    }
    case WM_CAPTURECHANGED:
        dragging_ = pressed_ = -1;
        if (carry_.on) {  // taken away: as it was
            const auto now = ticks();
            for (int row = 0; row < rows(); ++row) rows_[row].top.aim(static_cast<float>(row_rect(shapes_, row).top), now, ms(kValueMs));
            settled_at_ = now + ms(kValueMs);
        }
        carry_ = {};
        animate();
        return 0;
    case WM_MOUSEWHEEL: {
        POINT p{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
        ScreenToClient(window_, &p);
        const int row = row_at(shapes_, MulDiv(p.y, 96, dpi_));
        wheel_rest_ += GET_WHEEL_DELTA_WPARAM(wparam);  // precision wheels send fractions of a notch
        const int notches = wheel_rest_ / WHEEL_DELTA;
        wheel_rest_ -= notches * WHEEL_DELTA;
        if (row >= 0 && notches && !closing_) move_slider(row, rows_[row].percent + notches * kWheelStep, ms(kHoverMs));
        return 0;
    }
    case WM_KEYDOWN: {
        if (closing_) return 0;
        const int key = static_cast<int>(wparam);
        if (key == VK_ESCAPE) {
            if (drawer_open_) open_holds(false);
            else close();
            return 0;
        }
        if (key == 'Z' && GetKeyState(VK_CONTROL) < 0) {
            if (shown(4)) press(4);
        } else if ((key == VK_UP || key == VK_DOWN) && GetKeyState(VK_CONTROL) < 0) {
            move_card(key == VK_UP ? -1 : 1);
        } else if (key == VK_TAB || key == VK_UP || key == VK_DOWN) {
            const bool back = key == VK_UP || (key == VK_TAB && GetKeyState(VK_SHIFT) < 0);
            const std::vector<int> order = tab_order();
            const int count = static_cast<int>(order.size());
            if (!count) return 0;
            const auto at = std::find(order.begin(), order.end(), focus_);
            focus_ = at == order.end() ? order[0] : order[(static_cast<int>(at - order.begin()) + (back ? count - 1 : 1)) % count];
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
