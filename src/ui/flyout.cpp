#include "ui/flyout.h"

#include <windowsx.h>
#include <dwmapi.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

#include "platform/appearance.h"
#include "platform/system.h"


namespace monilux {
namespace {

constexpr wchar_t kClass[] = L"Monilux.Flyout";
constexpr UINT_PTR kFrameTimer = 1;
constexpr UINT_PTR kStatusTimer = 2;
constexpr UINT_PTR kPeekTimer = 3;
constexpr UINT kPeekMs = 1800;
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
    update(rows, linked);
    if (opening) {
        const auto now = GetTickCount64();
        slide_.set(animations_ ? 1.0f : 0.0f);
        slide_.aim(0, now, ms(kOpenMs));
        place();
        ShowWindow(window_, activate ? SW_SHOW : SW_SHOWNOACTIVATE);
        animate();
    }
    if (activate) SetForegroundWindow(window_);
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

void Flyout::update(const std::vector<FlyoutRow>& rows, bool linked) {
    if (!window_) return;
    const auto now = GetTickCount64();
    const int chips_before = chips();
    strings_ = callbacks_.text();
    bool relayout = rows.size() != rows_.size() || linked != linked_ || chips() != chips_before;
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
        std::wstring focused;
        if (focus_ >= header_control(0) && focus_ < header_control(static_cast<int>(rows_.size()))) focused = rows_[focus_ - header_control(0)].data.id;
        rows_ = std::move(next);
        const auto height = static_cast<float>(full_height());
        if (first) height_.set(height);
        else height_.aim(height, now, ms(kValueMs));
        hovered_ = pressed_ = dragging_ = -1;
        // The keyboard stays with the monitor whose card has just opened or closed.
        focus_ = -1;
        for (std::size_t i = 0; i < rows.size() && !focused.empty(); ++i) {
            if (rows[i].id == focused && rows[i].kind == FlyoutRow::Kind::brightness) focus_ = header_control(static_cast<int>(i));
        }
    }
    linked_ = linked;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        rows_[i].data = rows[i];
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
    if (moving(GetTickCount64())) SetTimer(window_, kFrameTimer, kFrameMs, nullptr);
}

void Flyout::theme_changed() {
    if (!window_) return;
    light_ = light_theme();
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
    access_.detach();
    if (window_) {
        const HWND window = window_;
        window_ = nullptr;
        DestroyWindow(window);
    }
    rows_.clear();
    shapes_.clear();
    canvas_.release();
    for (Tween& tween : button_hover_) tween.set(0);
    hovered_ = pressed_ = dragging_ = focus_ = -1;
    busy_ = closing_ = tracking_ = peeking_ = false;
    done_until_ = 0;
    wheel_rest_ = 0;
}

void Flyout::paint() {
    canvas_.paint(window_, dpi_, static_cast<float>(flyout::kWidth), strings_.rtl, [this] { draw(); });
}

void Flyout::draw() {
    canvas_.clear(palette(light_, backdrop_).background);
    const auto now = GetTickCount64();
    for (int i = 0; i < rows(); ++i) {
        if (shapes_[i].kind == RowShape::Kind::monitor) draw_card(i, now);
    }
    draw_footer(now);
}

float Flyout::top_at(int row, std::uint64_t now) const { return rows_[row].top.at(now); }

// A card reaches down to the next one, or to the end of the cards while the window grows.
float Flyout::card_bottom(int row, std::uint64_t now) const {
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
    const std::wstring value = std::to_wstring(std::lround(shown)) + L"%";  // counts with the slider

    auto area = to_d2d(slider_rect(shapes_, index));
    area.top += lift;
    area.bottom += lift;
    const float middle = (area.top + area.bottom) / 2.0f;
    if (compact) {
        // One line: what it is, in words, the slider, the value.
        const wchar_t glyph = row.data.kind == FlyoutRow::Kind::volume ? L'\uE767' : L'\uE7A1';
        canvas_.glyph(glyph, {flyout::kPadding + 9.0f, middle}, 14, colors.secondary);
        canvas_.text(row.data.label, D2D1::RectF(flyout::kPadding + 26.0f, middle - 11,
                                                 flyout::kPadding + static_cast<float>(flyout::kCompactLabel), middle + 11),
                     Canvas::Font::caption, colors.secondary);
        canvas_.text(value, D2D1::RectF(right - 44, middle - 11, right, middle + 11), Canvas::Font::caption, colors.secondary,
                     Canvas::Align::trailing);
    } else {
        const float top = top_at(index, now), text_top = top + 10, text_bottom = top + 34;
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
        // Room for the arrow at the end of every card, so that the values stand in one column.
        const float value_right = right - 24;
        canvas_.text(row.data.label, D2D1::RectF(flyout::kPadding + 28.0f, text_top, value_right - 50, text_bottom),
                     Canvas::Font::strong, colors.text);
        canvas_.text(value, D2D1::RectF(value_right - 48, text_top, value_right, text_bottom), Canvas::Font::text, colors.secondary,
                     Canvas::Align::trailing);
        if (row.data.expandable) {
            canvas_.glyph(row.data.expanded ? L'\uE70E' : L'\uE70D', {right - 7, (text_top + text_bottom) / 2},
                          11 + row.header.at(now), row.data.expanded ? colors.high : colors.secondary);
        }
    }

    const float from = static_cast<float>(thumb_x(0, compact)), to = static_cast<float>(thumb_x(100, compact));
    const float at = from + (to - from) * level;
    const float thickness = (compact ? 4.0f : 6.0f) + hover;
    canvas_.line({from, middle}, {to, middle}, colors.track, thickness);
    // The filled part runs from violet to orange and warms up as the level rises.
    const auto end = mix(colors.low, colors.high, level);
    canvas_.gradient({from, middle}, {at, middle}, colors.low, end, thickness);

    const float radius = static_cast<float>(flyout::kThumbRadius) - (compact ? 2.0f : 0.0f);
    auto glow = end;
    glow.a = 0.14f + 0.18f * hover;
    canvas_.circle({at, middle}, radius + 2.0f + 3.0f * level + 3.0f * hover, glow);
    canvas_.circle({at, middle}, radius + hover, colors.thumb);
    canvas_.circle({at, middle}, radius * 0.45f + (dragging_ == index ? 1.5f : 0.0f), end);
    if (focus_ == index) canvas_.outline(area, 8, colors.text);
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

    // The strip of the footer, with a title at its start.
    const float width = static_cast<float>(flyout::kWidth), strip = button_rect(0).top - (flyout::kFooterHeight - flyout::kButtonSize) / 2.0f;
    // Longer than it is: while the window grows it may be a frame ahead of its contents.
    canvas_.fill(D2D1::RectF(0, strip, width, strip + 2 * flyout::kFooterHeight), 0, D2D1::ColorF(0x000000, light_ ? 0.04f : 0.2f));
    canvas_.text(strings_.title, D2D1::RectF(flyout::kPadding, strip, button_rect(kButtons - 1).left - 8.0f, strip + flyout::kFooterHeight),
                 Canvas::Font::strong, colors.secondary);

    // Saved profiles above it, by name: the one in use is filled.
    for (int i = 0; i < chips(); ++i) {
        const FlyoutChip& chip = strings_.profiles[i];
        const Rect r = button_rect(kButtons + i);
        const float hover = button_hover_[kButtons + i].at(now);
        const float shrink = pressed_ == rows() + kButtons + i ? 2.0f : 0.0f;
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

    // Buttons from the end of the row: settings, link, refresh, theme, screens off.
    const wchar_t* const glyphs[] = {kSettingsGlyph, kLinkGlyph, kRefreshGlyph};
    for (int i = 0; i < kButtons; ++i) {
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
        // The theme button shows what is on now: a sun in light mode, a moon in dark mode.
        const wchar_t* const glyph = i < 3 ? glyphs[i] : i == 4 ? L"\uE7E8" : light_ ? L"\uE706" : L"\uE708";
        canvas_.turned_text(glyph, to_d2d(r), Canvas::Font::icon, active ? D2D1::ColorF(0x1B1B1F) : colors.text, centre, angle);
        if (focus_ == rows() + i) canvas_.outline(shape, 8, colors.text);
    }

    // Says what the pointed button does, or what is happening, in a bubble above it.
    const auto is_button = [&](int control) { return control >= rows() && control < rows() + buttons(); };
    int button = is_button(hovered_) ? hovered_ - rows() : is_button(focus_) ? focus_ - rows() : -1;
    if (button >= kButtons) button = -1;  // a profile shows its name itself
    // A refresh and its result come before the description of the pointed button.
    if (busy_ || (done_until_ && now < busy_since_ + kMinBusyMs)) draw_hint(2, strings_.refreshing);
    else if (done_until_ && now < done_until_) draw_hint(2, strings_.up_to_date);
    else if (button >= 0) draw_hint(button, button_name(button));

}

std::wstring Flyout::button_name(int button) const {
    if (button == 0) return strings_.settings;
    if (button == 1) return linked_ ? strings_.each_monitor : strings_.one_slider;
    if (button == 2) return strings_.read_again;
    if (button == 3) return strings_.theme;
    if (button == 4) return strings_.screens_off;
    return strings_.profiles[button - kButtons].name;
}

std::vector<AccessNode> Flyout::access_nodes() const {
    std::vector<AccessNode> nodes;
    if (!window_) return nodes;
    const auto pixels = [&](const Rect& r) {
        const int left = strings_.rtl ? flyout::kWidth - r.right : r.left, right = strings_.rtl ? flyout::kWidth - r.left : r.right;
        return RECT{MulDiv(left, dpi_, 96), MulDiv(r.top, dpi_, 96), MulDiv(right, dpi_, 96), MulDiv(r.bottom, dpi_, 96)};
    };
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
        AccessNode slider{L"row:" + std::to_wstring(i), name, UIA_SliderControlTypeId, pixels(slider_rect(shapes_, i))};
        slider.range = rows_[i].percent;
        slider.focused = focus_ == i;
        nodes.push_back(std::move(slider));
        if (!row.expandable) continue;
        AccessNode more{L"more:" + std::to_wstring(i), row.label,
                        UIA_CheckBoxControlTypeId, pixels(header_rect(shapes_, i))};
        more.toggled = row.expanded;
        nodes.push_back(std::move(more));
    }
    for (int i = 0; i < buttons(); ++i) {
        AccessNode button{L"button:" + std::to_wstring(i), button_name(i), UIA_ButtonControlTypeId, pixels(button_bounds(i))};
        button.invokable = true;
        button.focused = focus_ == rows() + i;
        if (i >= kButtons) button.toggled = strings_.profiles[i - kButtons].active;
        nodes.push_back(std::move(button));
    }
    return nodes;
}

void Flyout::access_invoke(const std::wstring& id) {
    const int number = static_cast<int>(std::wcstol(id.c_str() + id.find(L':') + 1, nullptr, 10));
    if (id.starts_with(L"button:") && number >= 0 && number < buttons()) press(number);
    if (id.starts_with(L"choice:")) press(number);
    if (id.starts_with(L"more:") && number >= 0 && number < rows()) press(buttons() + number);
}

void Flyout::draw_hint(int button, const std::wstring& hint) {
    const Palette colors = palette(light_, backdrop_);
    const Rect r = button_bounds(button);
    const float lift = static_cast<float>(full_height()) - height_.at(GetTickCount64());
    const float width = std::min(canvas_.text_width(hint, Canvas::Font::caption) + 18.0f, flyout::kWidth - 16.0f);
    const float left = std::clamp((r.left + r.right) / 2.0f - width / 2, 8.0f, flyout::kWidth - 8.0f - width);
    const float bottom = r.top - 3 - lift;
    const auto bubble = D2D1::RectF(left, bottom - 24, left + width, bottom);
    canvas_.fill(bubble, 6, light_ ? D2D1::ColorF(0xFFFFFF) : D2D1::ColorF(0x34343C));
    canvas_.outline(bubble, 6, colors.track, 1);
    canvas_.text(hint, bubble, Canvas::Font::caption, colors.text, Canvas::Align::center);
}

Rect Flyout::button_bounds(int button) const {
    return button < kButtons ? footer_button_rect(shapes_, chips(), button) : profile_rect(shapes_, chips(), button - kButtons);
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
        if (shapes_[i].kind == RowShape::Kind::choices) {
            for (int c = 0; c < shapes_[i].count && c < kMostChoices; ++c) {
                if (choice_rect(shapes_, i, c).contains(p.x, p.y)) return choice_control(i, c);
            }
            continue;
        }
        if (rows_[i].data.expandable && header_rect(shapes_, i).contains(p.x, p.y)) return header_control(i);
        if (slider_rect(shapes_, i).contains(p.x, p.y)) return i;
    }
    return -1;
}

void Flyout::hover(int control) {
    if (control == hovered_) return;
    const auto now = GetTickCount64();
    const auto aim = [&](int which, float value) {
        if (which >= 0 && which < rows()) rows_[which].hover.aim(value, now, ms(kHoverMs));
        else if (which >= rows() && which < rows() + buttons()) button_hover_[which - rows()].aim(value, now, ms(kHoverMs));
        else if (which >= header_control(0) && which < header_control(rows())) rows_[which - header_control(0)].header.aim(value, now, ms(kHoverMs));
    };
    aim(hovered_, 0);
    hovered_ = control;
    aim(hovered_, 1);
    animate();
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
        if (rows_[i].data.expandable) order.push_back(header_control(i));
    }
    for (int i = 0; i < buttons(); ++i) order.push_back(rows() + i);
    return order;
}

void Flyout::press(int button) {
    if (button == 0 && callbacks_.settings) callbacks_.settings();
    if (button == 1 && callbacks_.link) callbacks_.link();
    if (button == 2 && callbacks_.refresh) callbacks_.refresh();
    if (button == 3 && callbacks_.theme) callbacks_.theme();
    if (button == 4 && callbacks_.screens_off) callbacks_.screens_off();
    if (button >= kButtons && button < buttons() && callbacks_.profile) callbacks_.profile(button - kButtons);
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
        const auto now = GetTickCount64();
        if (wparam == kStatusTimer) {
            KillTimer(window_, kStatusTimer);
            done_until_ = 0;
            InvalidateRect(window_, nullptr, FALSE);
            return 0;
        }
        if (wparam == kPeekTimer) {
            KillTimer(window_, kPeekTimer);
            if (peeking_) close();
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
        else peeking_ = false;  // used: from now on it stays like one opened by hand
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
            move_slider(dragging_, percent_at(p.x, shapes_[dragging_].kind == RowShape::Kind::slider), ms(kHoverMs));  // glide to a clicked position
        }
        animate();
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (closing_) return 0;
        const POINT p = to_dips(lparam);
        if (peeking_) SetTimer(window_, kPeekTimer, kPeekMs, nullptr);  // not from under the pointer
        if (!tracking_) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
            tracking_ = TrackMouseEvent(&track) != FALSE;
        }
        if (dragging_ >= 0) move_slider(dragging_, percent_at(p.x, shapes_[dragging_].kind == RowShape::Kind::slider), 0);  // stays under the pointer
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
            close();
            return 0;
        }
        if (key == VK_TAB || key == VK_UP || key == VK_DOWN) {
            const bool back = key == VK_UP || (key == VK_TAB && GetKeyState(VK_SHIFT) < 0);
            const std::vector<int> order = tab_order();
            const int count = static_cast<int>(order.size());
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
