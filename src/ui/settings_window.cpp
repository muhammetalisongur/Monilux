#include "ui/settings_window.h"

#include <windowsx.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

#include "platform/system.h"
#include "../../res/resource.h"

namespace monilux {
namespace {

constexpr wchar_t kClass[] = L"Monilux.Settings";
constexpr UINT_PTR kFrameTimer = 1, kCaretTimer = 2, kHintTimer = 3;
constexpr float kWidth = 860, kHeight = 620, kSide = 230, kPad = 24, kGap = 6, kRow = 60, kOption = 36;
constexpr float kTitle = 72;  // height of the page title
constexpr int kListRows = 7;  // more options scroll
constexpr std::uint32_t kFast = 140, kSlow = 420;  // slow: from one page to another
constexpr wchar_t kPageGlyphs[] = {L'\uE713', L'\uE7F4', L'\uE706', L'\uE771', L'\uE734', L'\uE765', L'\uE946'};  // gear, monitor, sun, brush, star, keyboard, info
constexpr float kContentLeft = kSide + kPad, kContentRight = kWidth - kPad;

D2D1_RECT_F rect(float l, float t, float r, float b) { return D2D1::RectF(l, t, r, b); }
bool inside(const D2D1_RECT_F& r, D2D1_POINT_2F p) { return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom; }
bool interactive(const Item& item) {
    return item.enabled && item.kind != Item::Kind::heading && item.kind != Item::Kind::note;
}
D2D1_RECT_F page_rect(int i) { return rect(12, 20 + i * 44.0f, kSide - 4, 20 + i * 44.0f + 40); }

std::wstring clipboard_text(HWND window) {
    std::wstring result;
    if (OpenClipboard(window)) {
        if (const HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
            if (const auto* text = static_cast<const wchar_t*>(GlobalLock(data))) {
                result = text;
                GlobalUnlock(data);
            }
        }
        CloseClipboard();
    }
    return result;
}

void set_clipboard_text(HWND window, const std::wstring& text) {
    if (!OpenClipboard(window)) return;
    EmptyClipboard();
    const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* target = GlobalLock(memory)) {
            memcpy(target, text.c_str(), bytes);
            GlobalUnlock(memory);
            if (!SetClipboardData(CF_UNICODETEXT, memory)) GlobalFree(memory);
        }
    }
    CloseClipboard();
}

}  // namespace

void SettingsWindow::open() {
    if (window_) {
        ShowWindow(window_, SW_RESTORE);
        SetForegroundWindow(window_);
        return;
    }
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{sizeof(window_class)};
    window_class.lpfnWndProc = proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_MONILUX));
    window_class.lpszClassName = kClass;
    RegisterClassExW(&window_class);
    if (!canvas_.create()) return;

    POINT cursor{};
    GetCursorPos(&cursor);
    const HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    UINT x = 96, y = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &x, &y);
    dpi_ = x;
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT frame{0, 0, MulDiv(static_cast<int>(kWidth), dpi_, 96), MulDiv(static_cast<int>(kHeight), dpi_, 96)};
    AdjustWindowRectExForDpi(&frame, style, FALSE, 0, dpi_);
    const int width = frame.right - frame.left, height = frame.bottom - frame.top;
    text_ = model_.text();
    window_ = CreateWindowExW(0, kClass, text_.title.c_str(), style,
                              info.rcWork.left + (info.rcWork.right - info.rcWork.left - width) / 2,
                              info.rcWork.top + std::max(0L, (info.rcWork.bottom - info.rcWork.top - height) / 2), width, height,
                              nullptr, nullptr, instance, this);
    if (!window_) return;
    light_ = apps_are_light();
    animations_ = animations_enabled();
    backdrop_ = style_window(window_, light_, DWMSBT_MAINWINDOW);
    page_ = 0;
    selection_.set(0);
    enter_.set(0);
    enter_.aim(1, GetTickCount64(), ms(kSlow));
    refresh();
    ShowWindow(window_, SW_SHOW);
    SetForegroundWindow(window_);
    animate();
}

void SettingsWindow::close() {
    if (window_) DestroyWindow(window_);
}

void SettingsWindow::refresh() {
    if (!window_) return;
    text_ = model_.text();
    rtl_ = model_.rtl();
    SetWindowTextW(window_, text_.title.c_str());
    pages_ = model_.pages();
    items_ = model_.items(page_);
    for (const Item& item : items_) {
        if (item.kind == Item::Kind::field && item.id != focused_field_) {
            TextEdit edit(item.field_kind);
            edit.set(item.value);
            edits_.insert_or_assign(item.id, std::move(edit));
        }
        if (item.kind == Item::Kind::toggle) switches_[item.id].aim(item.on ? 1.0f : 0.0f, GetTickCount64(), ms(kFast));
    }
    if (focus_ >= static_cast<int>(items_.size())) focus_ = -1;
    layout();
    animate();
}

// Rows from top to bottom, without the scroll offset.
void SettingsWindow::layout() {
    placed_.assign(items_.size(), {});
    float y = kTitle;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const Item& item = items_[i];
        Placed& p = placed_[i];
        float height = kRow;
        const float detail_width = kContentRight - kContentLeft - 32;
        switch (item.kind) {
        case Item::Kind::heading:
            height = 34;
            break;
        case Item::Kind::note:
            height = canvas_.text_height(item.label, detail_width, Canvas::Font::caption) + 12;
            break;
        case Item::Kind::field:
            if (!item.options.empty()) height += item.options.size() * kOption + 8;
            break;
        default:
            break;
        }
        p.card = rect(kContentLeft, y, kContentRight, y + height);
        const float middle = y + kRow / 2;
        const float right = kContentRight - 16;
        switch (item.kind) {
        case Item::Kind::toggle: p.control = rect(right - 44, middle - 11, right, middle + 11); break;
        case Item::Kind::choice: p.control = rect(right - 230, middle - 17, right, middle + 17); break;
        case Item::Kind::segments: p.control = rect(kContentLeft + 12, middle - 18, right + 4, middle + 18); break;
        case Item::Kind::slider: {
            const float taken = item.button.empty() ? 0.0f : 42.0f;
            if (taken > 0) p.button = rect(right - 34, middle - 17, right, middle + 17);
            p.control = rect(right - 320 - taken, middle - 14, right - 56 - taken, middle + 14);
            break;
        }
        case Item::Kind::action:
        case Item::Kind::key: {
            const float w = std::max(90.0f, canvas_.text_width(item.button, Canvas::Font::text) + 28);
            p.button = rect(right - w, middle - 17, right, middle + 17);
            break;
        }
        case Item::Kind::field: {
            const float w = item.button.empty() ? 0 : std::max(90.0f, canvas_.text_width(item.button, Canvas::Font::text) + 28);
            if (w > 0) p.button = rect(right - w, middle - 17, right, middle + 17);
            const float field_right = w > 0 ? right - w - 8 : right;
            const float field_width = 230.0f;
            p.control = rect(field_right - field_width, middle - 17, field_right, middle + 17);
            break;
        }
        default: break;
        }
        y += height + (item.kind == Item::Kind::heading ? 0 : kGap);
    }
    content_height_ = y + kPad;
    const float limit = std::max(0.0f, content_height_ - kHeight);
    if (scroll_target_ > limit) scroll_to(limit);
}

float SettingsWindow::page_scroll() const { return scroll_.at(GetTickCount64()); }

void SettingsWindow::scroll_to(float target) {
    scroll_target_ = std::clamp(target, 0.0f, std::max(0.0f, content_height_ - kHeight));
    scroll_.aim(scroll_target_, GetTickCount64(), ms(kFast));
    animate();
}

bool SettingsWindow::moving(std::uint64_t now) const {
    if (!enter_.done(now) || !scroll_.done(now) || !selection_.done(now)) return true;
    for (const auto& [id, tween] : switches_) {
        if (!tween.done(now)) return true;
    }
    for (const auto& [id, tween] : hovers_) {
        if (!tween.done(now)) return true;
    }
    return false;
}

void SettingsWindow::animate() {
    if (!window_) return;
    InvalidateRect(window_, nullptr, FALSE);
    if (moving(GetTickCount64())) SetTimer(window_, kFrameTimer, 10, nullptr);
}

void SettingsWindow::draw() {
    const Palette colors = palette(light_, backdrop_);
    const auto now = GetTickCount64();
    canvas_.clear(colors.background);

    const float marker = 20 + selection_.at(now) * 44;
    canvas_.fill(rect(12, marker, kSide - 4, marker + 40), 8, colors.card);
    canvas_.fill(rect(16, marker + 11, 19, marker + 29), 1.5f, colors.high);
    for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
        const D2D1_RECT_F r = page_rect(i);
        if (hovered_page_ == i && i != page_) canvas_.fill(r, 8, colors.hover);
        canvas_.text(std::wstring(1, kPageGlyphs[i % 6]), rect(r.left + 12, r.top, r.left + 36, r.bottom), Canvas::Font::icon,
                     i == page_ ? colors.high : colors.secondary, Canvas::Align::center);
        canvas_.text(pages_[i], rect(r.left + 46, r.top, r.right - 6, r.bottom),
                     i == page_ ? Canvas::Font::strong : Canvas::Font::text, colors.text);
    }

    // Rows scroll away under the title.
    canvas_.clip(rect(kSide, kTitle - 12, kWidth, kHeight));
    for (std::size_t i = 0; i < items_.size(); ++i) draw_item(i, now);
    canvas_.unclip();

    if (page_ < static_cast<int>(pages_.size())) {
        canvas_.text(pages_[page_], rect(kContentLeft, 14, kContentRight, 56), Canvas::Font::title, colors.text);
    }
    const float limit = content_height_ - kHeight;
    if (limit > 0) {
        const float length = (kHeight - 80) * kHeight / content_height_;
        const float top = 64 + (kHeight - 80 - length) * scroll_.at(now) / limit;
        canvas_.fill(rect(kWidth - 8, top, kWidth - 4, top + length), 2, colors.track);
    }
    draw_list();
}

D2D1_RECT_F SettingsWindow::list_rect(std::size_t index) const {
    const Item& item = items_[index];
    D2D1_RECT_F control = placed_[index].control;
    control.top -= page_scroll();
    control.bottom -= page_scroll();
    const float height = std::min<int>(static_cast<int>(item.options.size()), kListRows) * kOption + 8;
    // Below the control, or above it when there is no room.
    float top = control.bottom + 4;
    if (top + height > kHeight - 8) top = std::max(8.0f, control.top - 4 - height);
    return rect(control.left, top, control.right, top + height);
}

int SettingsWindow::list_entry(std::size_t index, D2D1_POINT_2F at) const {
    const D2D1_RECT_F list = list_rect(index);
    if (!inside(list, at)) return -1;
    const int entry = static_cast<int>((at.y - list.top - 4 + list_scroll_) / kOption);
    return entry >= 0 && entry < static_cast<int>(items_[index].options.size()) ? entry : -1;
}

void SettingsWindow::scroll_list(std::size_t index, float target) {
    const int hidden = static_cast<int>(items_[index].options.size()) - kListRows;
    list_scroll_ = std::clamp(target, 0.0f, std::max(0, hidden) * kOption);
    InvalidateRect(window_, nullptr, FALSE);
}

void SettingsWindow::open_list(std::size_t index) {
    expanded_ = items_[index].id;
    list_hover_ = items_[index].selected;
    list_scroll_ = 0;
    scroll_list(index, (items_[index].selected - kListRows / 2) * kOption);  // the choice in view
}

void SettingsWindow::close_list() {
    if (expanded_.empty()) return;
    expanded_.clear();
    InvalidateRect(window_, nullptr, FALSE);
}

void SettingsWindow::choose(std::size_t index, int option) {
    const Item item = items_[index];  // the callback rebuilds the rows
    close_list();
    if (option >= 0 && option < static_cast<int>(item.options.size()) && option != item.selected && item.changed) {
        item.changed(option);
    }
    refresh();
}

void SettingsWindow::draw_list() {
    const auto index = find(expanded_);
    if (!index) return;
    const Palette colors = palette(light_, backdrop_);
    const Item& item = items_[*index];
    const D2D1_RECT_F list = list_rect(*index);
    auto back = colors.background;
    back.a = 1;
    canvas_.fill(rect(list.left - 1, list.top - 1, list.right + 1, list.bottom + 1), 9, colors.track);
    canvas_.fill(list, 8, back);
    canvas_.clip(rect(list.left, list.top + 4, list.right, list.bottom - 4));
    for (std::size_t o = 0; o < item.options.size(); ++o) {
        const float top = list.top + 4 + o * kOption - list_scroll_;
        if (top + kOption < list.top || top > list.bottom) continue;
        const bool chosen = static_cast<int>(o) == item.selected;
        if (static_cast<int>(o) == list_hover_) canvas_.fill(rect(list.left + 4, top + 2, list.right - 4, top + kOption - 2), 6, colors.hover);
        if (chosen) canvas_.fill(rect(list.left + 8, top + 11, list.left + 11, top + kOption - 11), 1.5f, colors.high);
        canvas_.text(item.options[o], rect(list.left + 20, top, list.right - 16, top + kOption),
                     chosen ? Canvas::Font::strong : Canvas::Font::text, colors.text);
    }
    canvas_.unclip();
    const float all = item.options.size() * kOption, visible = list.bottom - list.top - 8;
    if (all > visible) {
        const float length = std::max(24.0f, visible * visible / all);
        const float top = list.top + 4 + (visible - length) * list_scroll_ / (all - visible);
        canvas_.fill(rect(list.right - 7, top, list.right - 3, top + length), 2, colors.secondary);
    }
}

void SettingsWindow::draw_item(std::size_t index, std::uint64_t now) {
    const Palette colors = palette(light_, backdrop_);
    const Item& item = items_[index];
    const float shift = -scroll_.at(now) + (1 - enter_.at(now)) * 18;  // pages slide up into place
    const auto moved = [shift](D2D1_RECT_F r) {
        r.top += shift;
        r.bottom += shift;
        return r;
    };
    const D2D1_RECT_F card = moved(placed_[index].card);
    if (card.bottom < 0 || card.top > kHeight) return;
    const auto control = moved(placed_[index].control), button = moved(placed_[index].button);
    const float hover = hovers_.contains(item.id) ? hovers_.at(item.id).at(now) : 0.0f;
    const auto text_color = item.enabled ? colors.text : colors.secondary;

    if (item.kind == Item::Kind::heading) {
        canvas_.text(item.label, rect(card.left + 4, card.top + 6, card.right, card.bottom), Canvas::Font::strong, colors.text);
        return;
    }
    if (item.kind == Item::Kind::note) {
        canvas_.text(item.label, rect(card.left + 4, card.top + 2, card.right - 4, card.bottom), Canvas::Font::caption,
                     colors.secondary, Canvas::Align::leading, true);
        return;
    }

    auto back = colors.card;
    back.a += hover * 0.04f;
    canvas_.fill(card, 8, back);
    if (focus_ == static_cast<int>(index)) canvas_.outline(card, 8, colors.high);

    if (item.kind == Item::Kind::segments) {
        canvas_.fill(control, 8, colors.hover);
        const float width = (control.right - control.left) / item.options.size();
        for (std::size_t o = 0; o < item.options.size(); ++o) {
            const D2D1_RECT_F cell = rect(control.left + o * width + 3, control.top + 3, control.left + (o + 1) * width - 3, control.bottom - 3);
            const bool chosen = static_cast<int>(o) == item.selected;
            if (chosen) canvas_.fill(cell, 6, colors.high);
            canvas_.text(item.options[o], cell, chosen ? Canvas::Font::strong : Canvas::Font::text,
                         chosen ? D2D1::ColorF(0x1B1B1F) : colors.text, Canvas::Align::center);
        }
        return;
    }

    float label_right = card.right - 16;
    if (item.kind == Item::Kind::slider) label_right = control.left - 12;
    else if (item.kind == Item::Kind::toggle || item.kind == Item::Kind::choice || item.kind == Item::Kind::field) label_right = control.left - 12;
    else label_right = button.left - 12;
    const std::wstring& detail = hint_id_ == item.id ? hint_ : capturing_ == item.id ? text_.press_a_key : item.detail;
    const float first_line = card.top + (detail.empty() ? 0.0f : -9.0f);
    canvas_.text(item.label, rect(card.left + 16, first_line, label_right, first_line + kRow), Canvas::Font::text, text_color);
    if (!detail.empty()) {
        canvas_.text(detail, rect(card.left + 16, card.top + 20, label_right, card.top + kRow), Canvas::Font::caption,
                     hint_id_ == item.id ? colors.high : colors.secondary);
    }

    const auto draw_button = [&](const D2D1_RECT_F& r, const std::wstring& label, bool primary) {
        auto fill = primary ? mix(colors.high, colors.sun, hover) : colors.hover;
        if (!primary) fill.a *= 1.0f + hover;
        canvas_.fill(r, 6, fill);
        canvas_.text(label, r, Canvas::Font::text, primary ? D2D1::ColorF(0x1B1B1F) : text_color, Canvas::Align::center);
    };

    switch (item.kind) {
    case Item::Kind::toggle: {
        const float t = switches_.contains(item.id) ? switches_.at(item.id).at(now) : (item.on ? 1.0f : 0.0f);
        auto track = mix(colors.track, colors.high, t);
        if (!item.enabled) track.a *= 0.5f;
        canvas_.fill(control, 11, track);
        // the knob grows a little under the pointer
        canvas_.circle({control.left + 11 + 22 * t, (control.top + control.bottom) / 2}, 7 + hover, colors.thumb);
        break;
    }
    case Item::Kind::choice: {
        const bool open = expanded_ == item.id;
        canvas_.fill(control, 6, colors.hover);
        if (item.selected >= 0 && item.selected < static_cast<int>(item.options.size())) {
            canvas_.text(item.options[item.selected], rect(control.left + 12, control.top, control.right - 32, control.bottom),
                         Canvas::Font::text, text_color);
        }
        canvas_.text(open ? L"\uE70E" : L"\uE70D", rect(control.right - 30, control.top, control.right - 6, control.bottom),
                     Canvas::Font::icon, colors.secondary, Canvas::Align::center);
        break;
    }
    case Item::Kind::slider: {
        const float middle = (control.top + control.bottom) / 2;
        const float at = control.left + (control.right - control.left) * item.level / 100.0f;
        const auto end = mix(colors.low, colors.high, item.level / 100.0f);
        canvas_.line({control.left, middle}, {control.right, middle}, colors.track, 6);
        canvas_.gradient({control.left, middle}, {at, middle}, colors.low, end, 6);
        auto glow = end;
        glow.a = 0.15f + 0.2f * hover;
        canvas_.circle({at, middle}, 12 + 3 * hover, glow);
        canvas_.circle({at, middle}, 9 + hover, colors.thumb);
        canvas_.circle({at, middle}, 4, end);
        canvas_.text(std::to_wstring(item.level) + L"%", rect(control.right + 10, card.top, control.right + 56, card.top + kRow),
                     Canvas::Font::strong, colors.secondary, Canvas::Align::trailing);
        if (!item.button.empty()) draw_button(button, item.button, false);
        break;
    }
    case Item::Kind::action:
        draw_button(button, item.button, !item.quiet);
        break;
    case Item::Kind::key:
        canvas_.text(item.value, rect(card.left + 16, card.top, button.left - 14, card.top + kRow), Canvas::Font::strong,
                     colors.secondary, Canvas::Align::trailing);
        draw_button(button, item.button, capturing_ == item.id);
        break;
    case Item::Kind::field: {
        const bool focused = focused_field_ == item.id;
        canvas_.fill(control, 6, colors.hover);
        canvas_.fill(rect(control.left + 2, control.bottom - 2, control.right - 2, control.bottom), 1,
                     focused ? colors.high : colors.track);
        const TextEdit& edit = edits_.at(item.id);
        const std::wstring& content = edit.text();
        const D2D1_RECT_F area = rect(control.left + 10, control.top, control.right - 10, control.bottom);
        if (content.empty() && !focused) {
            canvas_.text(item.placeholder, area, Canvas::Font::text, colors.secondary);
        } else {
            if (content.empty()) canvas_.text(item.placeholder, area, Canvas::Font::text, colors.secondary);
            canvas_.clip(area);
            const float width = area.right - area.left;
            const float caret = canvas_.offset_of(content, edit.caret(), Canvas::Font::text);
            const float scroll = std::max(0.0f, caret - width + 4);
            // In a right-to-left layout the canvas is mirrored, so offsets still start at `area.left`.
            const auto x_of = [&](std::size_t position) {
                return area.left + canvas_.offset_of(content, position, Canvas::Font::text) - scroll;
            };
            if (focused && edit.caret() != edit.anchor()) {
                const float a = x_of(edit.anchor()), b = x_of(edit.caret());
                auto selection = colors.high;
                selection.a = 0.4f;
                canvas_.fill(rect(std::min(a, b), area.top + 7, std::max(a, b), area.bottom - 7), 2, selection);
            }
            canvas_.text(content, rect(area.left - scroll, area.top, area.left - scroll + 2000, area.bottom), Canvas::Font::text,
                         colors.text);
            if (focused && caret_on_) canvas_.line({x_of(edit.caret()), area.top + 8}, {x_of(edit.caret()), area.bottom - 8}, colors.text, 1.2f);
            canvas_.unclip();
        }
        if (!item.button.empty()) draw_button(button, item.button, true);
        for (std::size_t o = 0; o < item.options.size(); ++o) {
            const float top = card.top + kRow + o * kOption;
            if (static_cast<int>(o) == suggestion_) canvas_.fill(rect(card.left + 8, top + 2, card.right - 8, top + kOption - 2), 6, colors.hover);
            canvas_.text(L"\uE707", rect(card.left + 14, top, card.left + 36, top + kOption), Canvas::Font::icon, colors.secondary,
                         Canvas::Align::center);
            canvas_.text(item.options[o], rect(card.left + 46, top, card.right - 16, top + kOption), Canvas::Font::text, colors.text);
        }
        break;
    }
    default:
        break;
    }
}

D2D1_POINT_2F SettingsWindow::point(LPARAM lparam) const {
    float x = GET_X_LPARAM(lparam) * 96.0f / dpi_;
    if (rtl_) x = kWidth - x;
    return {x, GET_Y_LPARAM(lparam) * 96.0f / dpi_};
}

std::optional<std::size_t> SettingsWindow::item_at(D2D1_POINT_2F at) const {
    if (at.x < kSide || at.y < kTitle - 12) return std::nullopt;
    const D2D1_POINT_2F content{at.x, at.y + page_scroll()};
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (interactive(items_[i]) && inside(placed_[i].card, content)) return i;
    }
    return std::nullopt;
}

std::optional<std::size_t> SettingsWindow::find(const std::wstring& id) const {
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].id == id) return i;
    }
    return std::nullopt;
}

void SettingsWindow::select_page(int page) {
    if (page == page_ || page < 0 || page >= static_cast<int>(pages_.size())) return;
    leave_field();
    stop_capture();
    page_ = page;
    expanded_.clear();
    hovers_.clear();
    switches_.clear();
    edits_.clear();
    focus_ = -1;
    scroll_target_ = 0;
    scroll_.set(0);
    const auto now = GetTickCount64();
    selection_.aim(static_cast<float>(page), now, ms(kSlow));
    enter_.set(0);
    enter_.aim(1, now, ms(kSlow));
    refresh();
}

void SettingsWindow::set_slider(std::size_t index, float x) {
    Item& item = items_[index];
    const D2D1_RECT_F control = placed_[index].control;
    const int level = std::clamp(static_cast<int>(std::lround((x - control.left) * 100 / (control.right - control.left))), 0, 100);
    if (level == item.level) return;
    item.level = level;
    InvalidateRect(window_, nullptr, FALSE);
    if (item.changed) item.changed(level);
}

void SettingsWindow::focus_field(const std::wstring& id) {
    if (focused_field_ == id) return;
    leave_field();
    focused_field_ = id;
    suggestion_ = -1;
    caret_on_ = true;
    SetTimer(window_, kCaretTimer, std::max(GetCaretBlinkTime(), 200u), nullptr);
}

void SettingsWindow::leave_field() {
    if (focused_field_.empty()) return;
    const std::wstring id = focused_field_;
    focused_field_.clear();
    KillTimer(window_, kCaretTimer);
    const auto index = find(id);
    // Search fields wait for Enter; values such as coordinates are saved on leaving.
    if (index && items_[*index].button.empty()) submit(id);
}

void SettingsWindow::submit(const std::wstring& id) {
    const auto index = find(id);
    const auto edit = edits_.find(id);
    if (index && edit != edits_.end() && items_[*index].submitted) {
        const auto callback = items_[*index].submitted;  // the callback may rebuild the rows
        const std::wstring text = edit->second.text();
        if (items_[*index].clears) edit->second.set(L"");
        callback(text);
    }
}

void SettingsWindow::show_hint(const std::wstring& id, const std::wstring& text) {
    hint_id_ = id;
    hint_ = text;
    SetTimer(window_, kHintTimer, 2500, nullptr);
    InvalidateRect(window_, nullptr, FALSE);
}

void SettingsWindow::type(const std::wstring& text) {
    const auto edit = edits_.find(focused_field_);
    const auto index = find(focused_field_);
    if (edit == edits_.end() || !index) return;
    if (!edit->second.insert(text) && items_[*index].field_kind != FieldKind::text) show_hint(focused_field_, text_.numbers_only);
    caret_on_ = true;
    suggestion_ = -1;
    InvalidateRect(window_, nullptr, FALSE);
}

void SettingsWindow::pick(std::size_t index, int suggestion) {
    const Item item = items_[index];
    if (suggestion < 0 || suggestion >= static_cast<int>(item.options.size())) return;
    focused_field_.clear();
    suggestion_ = -1;
    KillTimer(window_, kCaretTimer);
    if (item.changed) item.changed(suggestion);
    refresh();
}

void SettingsWindow::stop_capture() {
    if (capturing_.empty()) return;
    capturing_.clear();
    if (model_.capturing) model_.capturing(false);
}

void SettingsWindow::capture_key(int key) {
    if (key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU || key == VK_LWIN || key == VK_RWIN) return;
    const auto index = find(capturing_);
    if (!index) {
        stop_capture();
        return;
    }
    const Item item = items_[*index];
    const unsigned modifiers = (GetKeyState(VK_MENU) < 0 ? kAlt : 0) | (GetKeyState(VK_CONTROL) < 0 ? kControl : 0) |
                               (GetKeyState(VK_SHIFT) < 0 ? kShift : 0) |
                               (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0 ? kWin : 0);
    std::optional<KeyBinding> binding;
    if (key == VK_DELETE || key == VK_BACK) {
        binding = std::nullopt;
    } else if (key != VK_ESCAPE) {
        binding = KeyBinding{modifiers, static_cast<unsigned>(key)};
        if (is_reserved(*binding)) {
            show_hint(item.id, text_.reserved);
            return;
        }
        // A bare letter, digit or editing key would be taken away from every program.
        const bool typing = (key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z') || (key >= VK_SPACE && key <= VK_DOWN) ||
                            key == VK_RETURN || key == VK_TAB;
        if (typing && (modifiers & (kAlt | kControl | kWin)) == 0) {
            show_hint(item.id, text_.needs_modifier);
            return;
        }
    }
    capturing_.clear();
    if (key != VK_ESCAPE && item.captured) item.captured(binding);
    if (model_.capturing) model_.capturing(false);
    refresh();
}

void SettingsWindow::activate(std::size_t index, D2D1_POINT_2F at) {
    const Item item = items_[index];  // callbacks rebuild the rows
    switch (item.kind) {
    case Item::Kind::toggle:
        if (item.toggled) item.toggled(!item.on);
        break;
    case Item::Kind::choice:
        if (expanded_ == item.id) close_list();
        else open_list(index);
        break;
    case Item::Kind::segments: {
        const D2D1_RECT_F control = placed_[index].control;
        const int option = static_cast<int>((at.x - control.left) * item.options.size() / (control.right - control.left));
        if (option >= 0 && option < static_cast<int>(item.options.size()) && option != item.selected && item.changed) item.changed(option);
        break;
    }
    case Item::Kind::action:
        if (item.clicked) item.clicked();
        break;
    case Item::Kind::key:
        if (capturing_ == item.id) {
            stop_capture();
        } else {
            stop_capture();
            capturing_ = item.id;
            if (model_.capturing) model_.capturing(true);
        }
        break;
    default:
        break;
    }
    refresh();
}

void SettingsWindow::click(D2D1_POINT_2F at, bool shift) {
    // An open list takes the click: an entry chooses, anything else only closes it.
    if (const auto open = find(expanded_)) {
        const int entry = list_entry(*open, at);
        if (entry >= 0) choose(*open, entry);
        else if (!inside(list_rect(*open), at)) close_list();
        return;
    }
    for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
        if (inside(page_rect(i), at)) {
            select_page(i);
            return;
        }
    }
    const auto index = item_at(at);
    const D2D1_POINT_2F content{at.x, at.y + page_scroll()};
    if (!index || items_[*index].id != focused_field_) leave_field();
    if (!index) return;
    const Item& item = items_[*index];
    const Placed& p = placed_[*index];
    focus_ = -1;
    if (item.kind == Item::Kind::slider) {
        if (!item.button.empty() && inside(p.button, content)) {
            if (const auto remove = item.clicked) remove();
            refresh();
            return;
        }
        const D2D1_RECT_F grab = rect(p.control.left - 12, p.control.top, p.control.right + 12, p.control.bottom);
        if (inside(grab, content)) {
            dragging_ = item.id;
            SetCapture(window_);
            set_slider(*index, content.x);
        }
    } else if (item.kind == Item::Kind::field) {
        if (!item.options.empty() && content.y >= p.card.top + kRow) {
            pick(*index, static_cast<int>((content.y - p.card.top - kRow) / kOption));
        } else if (inside(p.button, content)) {
            submit(item.id);
        } else if (inside(p.control, content)) {
            const std::wstring id = item.id;
            focus_field(id);
            if (const auto found = edits_.find(id); found != edits_.end()) {
                found->second.place(canvas_.position_at(found->second.text(), content.x - p.control.left - 10, Canvas::Font::text), shift);
                selecting_ = true;
                SetCapture(window_);
            }
        }
    } else if (item.kind == Item::Kind::key) {
        if (inside(p.button, content)) activate(*index, content);
    } else if (item.kind == Item::Kind::action) {
        if (inside(p.button, content)) activate(*index, content);
    } else if (item.kind == Item::Kind::segments) {
        if (inside(p.control, content)) activate(*index, content);
    } else {
        activate(*index, content);
    }
    animate();
}

void SettingsWindow::key_down(int key) {
    const bool control = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
    if (!capturing_.empty()) {
        capture_key(key);
        return;
    }
    if (!focused_field_.empty() && key != VK_TAB) {
        const auto found = edits_.find(focused_field_);
        if (found == edits_.end()) return;
        TextEdit& edit = found->second;
        if (const auto index = find(focused_field_); index && !items_[*index].options.empty()) {
            const int count = static_cast<int>(items_[*index].options.size());
            if (key == VK_DOWN || key == VK_UP) {
                suggestion_ = (suggestion_ + (key == VK_DOWN ? 1 : count) + (suggestion_ < 0 && key == VK_UP ? 1 : 0)) % count;
                InvalidateRect(window_, nullptr, FALSE);
                return;
            }
            if (key == VK_RETURN && suggestion_ >= 0) {
                pick(*index, suggestion_);
                return;
            }
        }
        const std::wstring before = edit.text();
        if (key == VK_RETURN) submit(focused_field_);
        else if (key == VK_ESCAPE) focused_field_.clear(), KillTimer(window_, kCaretTimer), refresh();
        else if (key == VK_LEFT) rtl_ ? edit.right(shift) : edit.left(shift);
        else if (key == VK_RIGHT) rtl_ ? edit.left(shift) : edit.right(shift);
        else if (key == VK_HOME) edit.home(shift);
        else if (key == VK_END) edit.end(shift);
        else if (key == VK_DELETE) edit.erase();
        else if (key == VK_BACK) edit.backspace();
        else if (control && key == 'A') edit.select_all();
        else if (control && (key == 'C' || key == 'X') && !edit.selected().empty()) {
            set_clipboard_text(window_, edit.selected());
            if (key == 'X') edit.erase();
        } else if (control && key == 'V') {
            type(clipboard_text(window_));
            return;
        }
        caret_on_ = true;
        InvalidateRect(window_, nullptr, FALSE);
        if (const auto still = edits_.find(focused_field_); still != edits_.end() && still->second.text() != before) {
            suggestion_ = -1;
        }
        return;
    }
    if (const auto open = find(expanded_)) {
        const int count = static_cast<int>(items_[*open].options.size());
        if (key == VK_DOWN || key == VK_UP) {
            list_hover_ = std::clamp(list_hover_ + (key == VK_DOWN ? 1 : -1), 0, count - 1);
            if (list_hover_ * kOption < list_scroll_) scroll_list(*open, list_hover_ * kOption);
            else if ((list_hover_ + 1) * kOption > list_scroll_ + kListRows * kOption) {
                scroll_list(*open, (list_hover_ + 1 - kListRows) * kOption);
            }
            InvalidateRect(window_, nullptr, FALSE);
        } else if (key == VK_RETURN || key == VK_SPACE) {
            choose(*open, list_hover_);
        } else if (key == VK_ESCAPE || key == VK_TAB) {
            close_list();
        }
        return;
    }
    if (key == VK_ESCAPE) {
        close();
        return;
    }
    if (key == VK_TAB && control) {
        select_page((page_ + (shift ? static_cast<int>(pages_.size()) - 1 : 1)) % static_cast<int>(pages_.size()));
        return;
    }
    if (key == VK_TAB || (focus_ >= 0 && (key == VK_UP || key == VK_DOWN))) {
        const bool back = key == VK_UP || (key == VK_TAB && shift);
        leave_field();
        int next = focus_;
        for (std::size_t step = 0; step < items_.size(); ++step) {
            next = (next + (back ? -1 : 1) + static_cast<int>(items_.size())) % static_cast<int>(items_.size());
            if (next >= 0 && interactive(items_[next])) break;
        }
        focus_ = next;
        if (focus_ >= 0) {
            if (items_[focus_].kind == Item::Kind::field) focus_field(items_[focus_].id);
            const D2D1_RECT_F card = placed_[focus_].card;
            if (card.top - scroll_target_ < kTitle) scroll_to(card.top - kTitle);
            else if (card.bottom - scroll_target_ > kHeight) scroll_to(card.bottom - kHeight + kPad);
        }
    } else if (focus_ >= 0 && focus_ < static_cast<int>(items_.size())) {
        const Item item = items_[focus_];
        if (item.kind == Item::Kind::slider) {
            const int step = key == VK_LEFT ? -1 : key == VK_RIGHT ? 1 : key == VK_PRIOR ? 10 : key == VK_NEXT ? -10 : 0;
            if (step && item.changed) item.changed(std::clamp(item.level + step, 0, 100)), refresh();
        } else if ((item.kind == Item::Kind::choice || item.kind == Item::Kind::segments) && (key == VK_LEFT || key == VK_RIGHT)) {
            const int count = static_cast<int>(item.options.size());
            if (count && item.changed) item.changed((item.selected + (key == VK_RIGHT ? 1 : count - 1)) % count), refresh();
        } else if (key == VK_RETURN || key == VK_SPACE) {
            activate(focus_, {0, 0});
        }
    } else if (key == VK_PRIOR || key == VK_NEXT) {
        scroll_to(scroll_target_ + (key == VK_NEXT ? 300.0f : -300.0f));
    }
    animate();
}

LRESULT CALLBACK SettingsWindow::proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        auto* self = static_cast<SettingsWindow*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self && self->window_ == window ? self->handle(message, wparam, lparam)
                                           : DefWindowProcW(window, message, wparam, lparam);
}

LRESULT SettingsWindow::handle(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_PAINT:
        canvas_.paint(window_, dpi_, kWidth, rtl_, [this] { draw(); });
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SETTINGCHANGE:
        // Light, dark or transparency changed while the window is open.
        if (lparam && lstrcmpW(reinterpret_cast<const wchar_t*>(lparam), L"ImmersiveColorSet") == 0) {
            light_ = apps_are_light();
            animations_ = animations_enabled();
            backdrop_ = style_window(window_, light_, DWMSBT_MAINWINDOW);
            InvalidateRect(window_, nullptr, FALSE);
        }
        break;
    case WM_TIMER:
        if (wparam == kCaretTimer) {
            caret_on_ = !caret_on_;
        } else if (wparam == kHintTimer) {
            KillTimer(window_, kHintTimer);
            hint_id_.clear();
        } else if (!moving(GetTickCount64())) {
            KillTimer(window_, kFrameTimer);
        }
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        SetFocus(window_);
        click(point(lparam), (wparam & MK_SHIFT) != 0);
        return 0;
    case WM_MOUSEMOVE: {
        const D2D1_POINT_2F at = point(lparam);
        if (!tracking_) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
            tracking_ = TrackMouseEvent(&track) != FALSE;
        }
        if (!dragging_.empty()) {
            if (const auto index = find(dragging_)) set_slider(*index, at.x);
            return 0;
        }
        if (selecting_) {
            const auto index = find(focused_field_);
            const auto found = edits_.find(focused_field_);
            if (index && found != edits_.end()) {
                found->second.place(canvas_.position_at(found->second.text(), at.x - placed_[*index].control.left - 10,
                                                        Canvas::Font::text), true);
                InvalidateRect(window_, nullptr, FALSE);
            }
            return 0;
        }
        if (const auto open = find(expanded_)) {
            const int entry = list_entry(*open, at);
            if (entry != list_hover_ && entry >= 0) {
                list_hover_ = entry;
                InvalidateRect(window_, nullptr, FALSE);
            }
            return 0;
        }
        const auto index = item_at(at);
        if (index && items_[*index].kind == Item::Kind::field && !items_[*index].options.empty()) {
            const float below = at.y + page_scroll() - placed_[*index].card.top - kRow;
            const int entry = below < 0 ? -1 : static_cast<int>(below / kOption);
            if (entry != suggestion_) {
                suggestion_ = entry;
                InvalidateRect(window_, nullptr, FALSE);
            }
        }
        const std::wstring now_hovered = index ? items_[*index].id : L"";
        int page = -1;
        for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
            if (inside(page_rect(i), at)) page = i;
        }
        if (now_hovered != hovered_ || page != hovered_page_) {
            const auto now = GetTickCount64();
            if (!hovered_.empty()) hovers_[hovered_].aim(0, now, ms(kFast));
            if (!now_hovered.empty()) hovers_[now_hovered].aim(1, now, ms(kFast));
            hovered_ = now_hovered;
            hovered_page_ = page;
            animate();
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        tracking_ = false;
        if (!hovered_.empty()) hovers_[hovered_].aim(0, GetTickCount64(), ms(kFast));
        hovered_.clear();
        hovered_page_ = -1;
        animate();
        return 0;
    case WM_LBUTTONUP:
        if (!dragging_.empty() || selecting_) ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        if (!dragging_.empty()) {
            dragging_.clear();
            refresh();
        }
        selecting_ = false;
        return 0;
    case WM_MOUSEWHEEL:
        if (const auto open = find(expanded_)) {
            scroll_list(*open, list_scroll_ - GET_WHEEL_DELTA_WPARAM(wparam) * kOption * 2 / WHEEL_DELTA);
            return 0;
        }
        scroll_to(scroll_target_ - GET_WHEEL_DELTA_WPARAM(wparam) * 60.0f / WHEEL_DELTA);
        return 0;
    case WM_KEYDOWN:
        key_down(static_cast<int>(wparam));
        return 0;
    case WM_SYSKEYDOWN:
        if (!capturing_.empty()) {
            capture_key(static_cast<int>(wparam));
            return 0;
        }
        break;
    case WM_CHAR:
        if (!focused_field_.empty() && wparam >= 0x20 && wparam != 0x7F) type(std::wstring(1, static_cast<wchar_t>(wparam)));
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wparam) == WA_INACTIVE) stop_capture();
        break;
    case WM_DPICHANGED: {
        dpi_ = HIWORD(wparam);
        const auto* suggested = reinterpret_cast<const RECT*>(lparam);
        SetWindowPos(window_, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                     suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_CLOSE:
        leave_field();
        stop_capture();
        DestroyWindow(window_);
        return 0;
    case WM_DESTROY:
        window_ = nullptr;
        canvas_.release();
        edits_.clear();
        switches_.clear();
        hovers_.clear();
        items_.clear();
        placed_.clear();
        focused_field_.clear();
        expanded_.clear();
        capturing_.clear();
        hint_id_.clear();
        dragging_.clear();
        hovered_.clear();
        focus_ = hovered_page_ = suggestion_ = -1;
        scroll_target_ = 0;
        scroll_.set(0);
        tracking_ = selecting_ = false;
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window_, message, wparam, lparam);
}

}  // namespace monilux
