#include "ui/settings_window.h"

#include <windowsx.h>
#include <shellscalingapi.h>

#include <algorithm>
#include "core/percent.h"
#include "core/motion.h"
#include "core/scrollbar.h"
#include <cmath>

#include "core/clock_schedule.h"
#include "platform/system.h"
#include "../../res/resource.h"

namespace monilux {
namespace {

constexpr wchar_t kClass[] = L"Monilux.Settings";
constexpr UINT_PTR kFrameTimer = 1, kCaretTimer = 2, kHintTimer = 3, kScrollTimer = 4, kColourTimer = 5;
constexpr UINT kColourMs = 30;
constexpr UINT kRepeatDelayMs = 350, kRepeatMs = 70;
constexpr float kBarWidth = 18, kArrow = 18;
constexpr std::uint32_t kRowDelay = 45, kRowMs = 360, kSlide = 260, kListMs = 340;
constexpr int kStaggered = 10;  // later rows arrive together
constexpr float kRise = 34;
constexpr float kMinWidth = 560, kMinHeight = 440;
constexpr float kSideFull = 230, kSideIcons = 64, kCompactBelow = 700, kWidestContent = 760;
constexpr float kPad = 24, kGap = 6, kRow = 60, kOption = 36;
constexpr float kTitle = 72;  // height of the page title
constexpr int kPickerRows = 5;
constexpr float kColumn = 72, kColumnArrow = 26;
constexpr float kTile = 38, kTileGap = 6;  // the options under an open choice
constexpr float kGridGap = 8;  // between the pictures of a grid
constexpr float kInset = 52;               // words beside an icon
constexpr float kPicture = 18, kPreviewWidth = 64, kPreviewHeight = 36;
constexpr float kColourField = 168, kColourSide = 92;  // height of a field of hues, width of the two colours beside it
constexpr float kSegmentArrow = 40;  // beside segments that do not all fit
constexpr float kBanner = 88, kLogo = 64;
constexpr float kRemove = 34;  // the cross in a key's chip
constexpr float kChipGap = 4;  // between the keys of a combination
constexpr std::uint32_t kFast = 140, kSlow = 420;  // slow: from one page to another

D2D1_RECT_F rect(float l, float t, float r, float b) { return D2D1::RectF(l, t, r, b); }
bool inside(const D2D1_RECT_F& r, D2D1_POINT_2F p) { return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom; }
bool interactive(const Item& item) {
    return item.enabled && item.kind != Item::Kind::heading && item.kind != Item::Kind::note && item.kind != Item::Kind::strip && item.kind != Item::Kind::banner;
}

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
    constexpr DWORD style = WS_OVERLAPPEDWINDOW;
    RECT frame{0, 0, MulDiv(static_cast<int>(wanted_width_), dpi_, 96), MulDiv(static_cast<int>(wanted_height_), dpi_, 96)};
    AdjustWindowRectExForDpi(&frame, style, FALSE, 0, dpi_);
    const int width = std::min(frame.right - frame.left, info.rcWork.right - info.rcWork.left);
    const int height = std::min(frame.bottom - frame.top, info.rcWork.bottom - info.rcWork.top);
    text_ = model_.text();
    window_ = CreateWindowExW(0, kClass, text_.title.c_str(), style,
                              info.rcWork.left + (info.rcWork.right - info.rcWork.left - width) / 2,
                              info.rcWork.top + std::max(0L, (info.rcWork.bottom - info.rcWork.top - height) / 2), width, height,
                              nullptr, nullptr, instance, this);
    if (!window_) return;
    light_ = apps_are_light();
    animations_ = animations_enabled();
    backdrop_ = style_window(window_, light_, DWMSBT_MAINWINDOW);
    page_ = page_id_ = 0;
    selection_.set(0);
    entered_ = GetTickCount64();
    picks_.clear();
    levels_.clear();
    closing_.clear();
    tops_.clear();
    depths_.clear();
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
    // Pages before this one may have come or gone.
    int place = 0;
    for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
        if (pages_[i].id == page_id_) place = i;
    }
    if (!pages_.empty()) page_id_ = pages_[place].id;
    if (place != page_) {
        page_ = place;
        selection_.set(static_cast<float>(place));
    }
    std::vector<Item> before = std::move(items_);
    const std::wstring focused = focus_ >= 0 && focus_ < static_cast<int>(before.size()) ? before[focus_].id : L"";
    items_ = model_.items(page_id_);
    hide_rows();
    for (const Item& item : items_) {
        const bool known = std::any_of(before.begin(), before.end(), [&](const Item& old) { return old.id == item.id; });
        if (!before.empty() && !known) {
            Tween& tween = appear_[item.id];
            tween.set(0);
            tween.aim(1, GetTickCount64(), ms(kSlide));
            tops_.erase(item.id);  // comes up where it belongs
            depths_.erase(item.id);
        }
        if (item.kind == Item::Kind::field && item.id != focused_field_) {
            TextEdit edit(item.field_kind);
            edit.set(item.value);
            edits_.insert_or_assign(item.id, std::move(edit));
        }
        if (item.kind == Item::Kind::toggle) switches_[item.id].aim(item.on ? 1.0f : 0.0f, GetTickCount64(), ms(kFast));
        if (item.fold) switches_[item.id].aim(item.fold == 2 ? 1.0f : 0.0f, GetTickCount64(), ms(kSlide));
        // Segments and sliders glide from where they were; new ones start in place.
        const auto follow = [&](std::map<std::wstring, Tween>& tweens, float target, std::uint32_t duration) {
            if (const auto [found, added] = tweens.try_emplace(item.id); added) found->second.set(target);
            else found->second.aim(target, GetTickCount64(), ms(duration));
        };
        if (item.kind == Item::Kind::segments) follow(picks_, static_cast<float>(item.selected), kSlide);
        if (item.kind == Item::Kind::slider) follow(levels_, static_cast<float>(item.level), item.id == dragging_ ? 0 : kSlide);
    }
    if (!focused.empty()) {  // rows above it may have come or gone
        const auto still = find(focused);
        focus_ = still ? static_cast<int>(*still) : -1;
    }
    if (focus_ >= static_cast<int>(items_.size())) focus_ = -1;
    layout();
    offer_results();
    animate();
}

// New results of a field open as a list under it, once.
void SettingsWindow::offer_results() {
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const Item& item = items_[i];
        if (item.kind != Item::Kind::field) continue;
        std::wstring all;
        for (const auto& option : item.options) all += option + L"\n";
        if (all == offered_) continue;
        offered_ = all;
        if (!all.empty()) {
            open_list(i);
            layout();
            reveal(item.id);
        }
        else if (expanded_ == item.id) close_list();
    }
}

// Rows from top to bottom, without the scroll offset.
float SettingsWindow::page_top(int page) const {
    const int count = static_cast<int>(pages_.size());
    const float top = 20 + page * 44.0f;
    if (page < 0 || page >= count || !pages_[page].bottom) return top;
    return std::max(top, height_ - 12 - (count - page) * 44.0f);
}

D2D1_RECT_F SettingsWindow::page_rect(int i) const {
    const float inset = compact() ? 8.0f : 12.0f;
    const float top = page_top(i);
    return rect(inset, top, side_ - (compact() ? 8 : 4), top + 40);
}

void SettingsWindow::layout() {
    RECT client{};
    if (window_ && GetClientRect(window_, &client) && client.right > 0) {
        width_ = client.right * 96.0f / dpi_;
        height_ = client.bottom * 96.0f / dpi_;
    }
    side_ = width_ < kCompactBelow ? kSideIcons : kSideFull;
    // A wide window keeps readable rows and centres them.
    const float content = std::min(kWidestContent, width_ - side_ - 2 * kPad);
    left_ = side_ + (width_ - side_ - content) / 2;
    right_ = left_ + content;
    const float choice_width = std::min(230.0f, content * 0.45f);
    const float track_width = std::min(264.0f, content * 0.45f);
    placed_.assign(items_.size(), {});
    float y = kTitle;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const Item& item = items_[i];
        Placed& p = placed_[i];
        float height = kRow;
        std::size_t head = i;
        while (item.joined && head > 0 && items_[head].joined) --head;
        p.head = head;
        p.inset = items_[head].icon ? kInset : 16.0f;
        const float detail_width = right_ - left_ - p.inset - 16;
        switch (item.kind) {
        case Item::Kind::heading:
            height = 34;
            break;
        case Item::Kind::banner:
            height = kBanner;
            break;
        case Item::Kind::note:
            height = canvas_.text_height(item.label, detail_width, item.reading ? Canvas::Font::text : Canvas::Font::caption) + 12;
            break;
        case Item::Kind::choice:
            if (item.grid) {
                p.columns = std::max(1, static_cast<int>((detail_width + kGridGap) / (item.picture_width + kGridGap)));
                p.tile_width = (detail_width - (p.columns - 1) * kGridGap) / p.columns;
                height = (static_cast<int>(item.options.size()) + p.columns - 1) / p.columns * (p.tile_width * item.picture_height / item.picture_width + kGridGap) + 14;
                break;
            }
            // Open, its options lie under it as tiles, as many beside each other as fit.
            if (item.id == expanded_ || item.id == closing_) {
                float widest = 90;
                for (const auto& option : item.options) widest = std::max(widest, canvas_.text_width(option, Canvas::Font::strong) + 28 + (item.pictures.empty() ? 0 : kPicture + 8));
                const int most = std::min(4, static_cast<int>(item.options.size()));
                p.columns = std::clamp(static_cast<int>((detail_width + kTileGap) / (widest + kTileGap)), 1, std::max(1, most));
                p.tile_width = (detail_width - (p.columns - 1) * kTileGap) / p.columns;
                if (item.views) {
                    p.tile_width = kPreviewWidth;
                    p.columns = std::max(1, static_cast<int>((detail_width + kTileGap) / (kPreviewWidth + kTileGap)));
                }
                const int lines = (static_cast<int>(item.options.size()) + p.columns - 1) / p.columns;
                if (item.id == expanded_) height += lines * (kTile + kTileGap) + 16;
            }
            break;
        case Item::Kind::strip:
            p.columns = std::max(1, static_cast<int>(detail_width / item.picture_width));
            height = (static_cast<int>(item.pictures.size()) + p.columns - 1) / p.columns * item.picture_height + 24;
            break;
        case Item::Kind::colour:
            height = kColourField + 24;
            break;
        case Item::Kind::field:
            // Results lie under it too, one to a line: their names are long.
            if (!item.options.empty() && (item.id == expanded_ || item.id == closing_)) {
                p.columns = 1;
                p.tile_width = detail_width;
                if (item.id == expanded_) height += item.options.size() * (kTile + kTileGap) + 16;
            }
            break;
        default:
            break;
        }
        if (item.joined) y -= kGap;
        p.card = rect(left_, y, right_, y + height);
        if (head != i) placed_[head].below = y + height - placed_[head].card.bottom;
        const float middle = y + kRow / 2;
        const float right = right_ - 16;
        switch (item.kind) {
        case Item::Kind::toggle: p.control = rect(right - 44, middle - 11, right, middle + 11); break;
        case Item::Kind::place: p.control = rect(right - 30, middle - 15, right, middle + 15); break;
        case Item::Kind::time: p.control = rect(right - 120, middle - 17, right, middle + 17); break;
        case Item::Kind::choice: {
            const float taken = item.button.empty() ? 0.0f : 42.0f;
            if (taken > 0) p.button = rect(right - 34, middle - 17, right, middle + 17);
            p.control = rect(right - choice_width - taken, middle - 17, right - taken, middle + 17);
            break;
        }
        case Item::Kind::colour:
            p.control = rect(left_ + p.inset, y + 12, right - kColourSide - 12, y + 12 + kColourField);
            p.button = rect(right - kColourSide, y + 12, right, y + 12 + kColourField);
            break;
        case Item::Kind::segments: p.control = rect(left_ + (p.inset > 16 ? p.inset : 12.0f), middle - 18, right + 4, middle + 18); break;
        case Item::Kind::slider: {
            const float taken = item.button.empty() ? 0.0f : 42.0f;
            if (taken > 0) p.button = rect(right - 34, middle - 17, right, middle + 17);
            p.control = rect(right - 56 - track_width - taken, middle - 14, right - 56 - taken, middle + 14);
            break;
        }
        case Item::Kind::action:
        case Item::Kind::key: {
            if (item.fold) {  // the arrow at the end of a section
                p.button = rect(right - 34, middle - 17, right, middle + 17);
                break;
            }
            const std::wstring& words = capturing_ == item.id ? text_.cancel : item.button;
            const float w = item.progress >= 0 ? std::min(200.0f, content * 0.35f) : std::max(90.0f, canvas_.text_width(words, Canvas::Font::text) + 28);
            p.button = rect(right - w, middle - 17, right, middle + 17);
            if (item.kind == Item::Kind::key && capturing_ == item.id) {
                float end = p.button.left - 8;
                if (chosen_key_) {
                    const float save = std::max(90.0f, canvas_.text_width(text_.save, Canvas::Font::text) + 28);
                    p.save = rect(end - save, middle - 17, end, middle + 17);
                    end = p.save.left - 8;
                }
                float keys = 0;
                for (const std::wstring& name : capture_parts(item)) keys += chip_width(name) + (keys > 0 ? kChipGap : 0);
                p.control = rect(std::max(left_ + 100, end - 4 - std::max(keys, 60.0f)), middle - 15, end - 4, middle + 15);
            } else if (item.kind == Item::Kind::key && item.clicked) {
                const float chip = canvas_.text_width(item.value, Canvas::Font::strong) + 14 + kRemove;
                p.control = rect(std::max(left_ + 140, p.button.left - 10 - chip), middle - 17, p.button.left - 10, middle + 17);
            }
            break;
        }
        case Item::Kind::field: {
            const float w = item.button.empty() ? 0 : std::max(90.0f, canvas_.text_width(item.button, Canvas::Font::text) + 28);
            if (w > 0) p.button = rect(right - w, middle - 17, right, middle + 17);
            const float field_right = w > 0 ? right - w - 8 : right;
            const float field_width = std::min(230.0f, content * 0.42f);
            p.control = rect(field_right - field_width, middle - 17, field_right, middle + 17);
            break;
        }
        default: break;
        }
        y += height + (item.kind == Item::Kind::heading ? 0 : kGap);
    }
    // What was already on the page glides to its new place and size.
    const auto now = GetTickCount64();
    const auto glide = [&](std::map<std::wstring, Tween>& tweens, const std::wstring& id, float target) {
        const auto [found, added] = tweens.try_emplace(id);
        if (added) found->second.set(target);
        else if (found->second.target() != target) found->second.aim(target, now, ms(kSlide));
    };
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const Placed& p = placed_[i];
        if (items_[i].id != carried_) glide(tops_, items_[i].id, p.card.top);
        glide(depths_, items_[i].id, p.card.bottom - p.card.top + p.below);
    }
    content_height_ = y + kPad;
    const float limit = std::max(0.0f, content_height_ - height_);
    if (scroll_target_ > limit) scroll_to(limit);
}

D2D1_RECT_F SettingsWindow::tile_rect(std::size_t index, int option) const {
    const Placed& p = placed_[index];
    if (items_[index].grid) {
        const float x = p.card.left + p.inset + (option % p.columns) * (p.tile_width + kGridGap);
        const float tall = p.tile_width * items_[index].picture_height / items_[index].picture_width, y = p.card.top + 11 + (option / p.columns) * (tall + kGridGap);
        return rect(x, y, x + p.tile_width, y + tall);
    }
    const float left = p.card.left + p.inset + (option % p.columns) * (p.tile_width + kTileGap);
    const float top = p.card.top + kRow + 10 + (option / p.columns) * (kTile + kTileGap);
    return rect(left, top, left + p.tile_width, top + kTile);
}

SettingsWindow::Segments SettingsWindow::segment_cells(std::size_t index, float chosen) const {
    const Item& item = items_[index];
    D2D1_RECT_F control = placed_[index].control;
    float room = control.right - control.left;
    std::vector<float> widths;
    float total = 0, widest = 0;
    for (const auto& option : item.options) {
        widths.push_back(item.glyphs ? 0 : canvas_.text_width(option, Canvas::Font::strong) + 30);
        total += widths.back();
        widest = std::max(widest, widths.back());
    }
    const float count = static_cast<float>(widths.size());
    if (widest * count <= room) std::ranges::fill(widths, room / count);
    else if (total < room) for (float& width : widths) width += (room - total) / count;
    Segments found;
    found.arrows = widest * count > room && total > room + 1;
    if (found.arrows) {
        control.left += kSegmentArrow;
        control.right -= kSegmentArrow;
        room -= 2 * kSegmentArrow;
    }
    found.area = control;
    auto& cells = found.cells;
    float left = control.left;
    for (const float width : widths) {
        cells.push_back(rect(left, control.top, left + width, control.bottom));
        left += width;
    }
    if (!found.arrows) return found;
    const int from = std::clamp(static_cast<int>(chosen), 0, static_cast<int>(cells.size()) - 1), to = std::min(from + 1, static_cast<int>(cells.size()) - 1);
    const float part = std::clamp(chosen - from, 0.0f, 1.0f);
    const auto middle = [&](int cell) { return (cells[cell].left + cells[cell].right) / 2 - control.left; };
    const float moved = std::clamp(middle(from) + (middle(to) - middle(from)) * part - room / 2, 0.0f, left - control.left - room);
    for (auto& cell : cells) {
        cell.left -= moved;
        cell.right -= moved;
    }
    return found;
}

int SettingsWindow::segment_arrow(std::size_t index, D2D1_POINT_2F content) const {
    const Item& item = items_[index];
    const D2D1_RECT_F control = placed_[index].control;
    if (item.kind != Item::Kind::segments || !inside(control, content)) return 0;
    const Segments row = segment_cells(index, static_cast<float>(item.selected));
    if (!row.arrows) return 0;
    if (content.x < row.area.left) return item.selected > 0 ? -1 : 0;
    return content.x >= row.area.right && item.selected + 1 < static_cast<int>(item.options.size()) ? 1 : 0;
}

int SettingsWindow::tile_at(std::size_t index, D2D1_POINT_2F content) const {
    if ((!items_[index].grid && items_[index].id != expanded_) || !placed_[index].columns) return -1;
    for (int o = 0; o < static_cast<int>(items_[index].options.size()); ++o) {
        if (inside(tile_rect(index, o), content)) return o;
    }
    return -1;
}

std::optional<std::size_t> SettingsWindow::popup() const {
    const auto index = find(expanded_);
    return index && items_[*index].kind == Item::Kind::time ? index : std::nullopt;
}

void SettingsWindow::reveal(const std::wstring& id) {
    const auto index = find(id);
    if (!index) return;
    const Placed& p = placed_[*index];
    float bottom = p.card.bottom + p.below;
    // A section inside a card: what unfolded under it.
    for (std::size_t i = *index + 1; items_[*index].fold == 2 && i < items_.size() && items_[i].joined && !items_[i].fold; ++i) bottom = placed_[i].card.bottom;
    if (p.card.top - scroll_target_ < kTitle) scroll_to(p.card.top - kTitle);
    else if (bottom - scroll_target_ > height_ - kPad) scroll_to(std::min(bottom - height_ + kPad, p.card.top - kTitle));
}

float SettingsWindow::page_scroll() const { return scroll_.at(GetTickCount64()); }

void SettingsWindow::scroll_to(float target) {
    scroll_target_ = std::clamp(target, 0.0f, std::max(0.0f, content_height_ - height_));
    scroll_.aim(scroll_target_, GetTickCount64(), ms(kFast));
    animate();
}

bool SettingsWindow::moving(std::uint64_t now) const {
    if (now - entered_ < kRowDelay * kStaggered + kRowMs && animations_) return true;
    if (!scroll_.done(now) || !selection_.done(now) || !list_.done(now) || !question_in_.done(now)) return true;
    for (const auto* tweens : {&picks_, &levels_, &appear_, &tops_, &depths_}) {
        for (const auto& [id, tween] : *tweens) {
            if (!tween.done(now)) return true;
        }
    }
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

    const float chosen = selection_.at(now);
    const int from = static_cast<int>(std::floor(chosen));
    const float marker = page_top(from) + (page_top(std::min(from + 1, static_cast<int>(pages_.size()) - 1)) - page_top(from)) * (chosen - from);
    const D2D1_RECT_F first = page_rect(0);
    canvas_.fill(rect(first.left, marker, first.right, marker + 40), 8, colors.card);
    canvas_.fill(rect(first.left + 4, marker + 11, first.left + 7, marker + 29), 1.5f, colors.high);
    for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
        const D2D1_RECT_F r = page_rect(i);
        if (hovered_page_ == i && i != page_) canvas_.fill(r, 8, colors.hover);
        canvas_.text(std::wstring(1, pages_[i].icon), rect(r.left + 12, r.top, r.left + 36, r.bottom), Canvas::Font::icon,
                     i == page_ ? colors.high : colors.secondary, Canvas::Align::center);
        if (!compact()) {
            canvas_.text(pages_[i].name, rect(r.left + 46, r.top, r.right - 6, r.bottom),
                         i == page_ ? Canvas::Font::strong : Canvas::Font::text, colors.text);
        }
        if (const std::wstring& badge = pages_[i].badge; !badge.empty()) {
            const float width = canvas_.text_width(badge, Canvas::Font::caption) + 16, middle = (r.top + r.bottom) / 2;
            const float name_end = r.left + 46 + canvas_.text_width(pages_[i].name, Canvas::Font::strong);
            if (compact() || name_end + 8 + width > r.right - 8) {
                canvas_.circle({r.left + 35, r.top + 10}, 4, colors.high);
            } else {
                const D2D1_RECT_F pill = rect(r.right - 8 - width, middle - 10, r.right - 8, middle + 10);
                canvas_.fill(pill, 10, colors.high);
                canvas_.text(badge, pill, Canvas::Font::caption, D2D1::ColorF(0x1B1B1F), Canvas::Align::center);
            }
        }
    }

    // Rows scroll away under the title.
    canvas_.clip(rect(side_, kTitle - 12, width_, height_));
    for (std::size_t i = 0; i < items_.size(); ++i) {
        float in = entrance(i, now);
        if (const auto found = appear_.find(items_[i].id); found != appear_.end()) in *= found->second.at(now);
        canvas_.fade(in);
        if (items_[i].id != carried_) draw_item(i, now, (1 - in) * (appear_.contains(items_[i].id) ? 8.0f : kRise));
    }
    if (const auto above = find(carried_)) {  // over all the others
        canvas_.fade(1);
        draw_item(*above, now, 0);
    }
    canvas_.fade(1);
    canvas_.unclip();

    if (page_ < static_cast<int>(pages_.size())) {
        const float in = entrance(0, now);
        canvas_.fade(in);
        canvas_.text(pages_[page_].name, rect(left_, 14 + (1 - in) * 14, right_, 56 + (1 - in) * 14), Canvas::Font::title, colors.text);
        canvas_.fade(1);
    }
    draw_bar(Bar::page);
    draw_list();
    draw_question(now);
}

D2D1_RECT_F SettingsWindow::list_rect(std::size_t index) const {
    D2D1_RECT_F control = placed_[index].control;
    control.top -= page_scroll();
    control.bottom -= page_scroll();
    control.left = control.right - picker_columns() * (kColumn + 4) - 8;
    const float height = kPickerRows * kOption + 2 * kColumnArrow + 8;
    // Below the control, or above it when there is no room.
    float top = control.bottom + 4;
    if (top + height > height_ - 8) top = std::max(8.0f, control.top - 4 - height);
    return rect(control.left, top, control.right, top + height);
}

bool SettingsWindow::picker_open() const {
    const auto index = find(expanded_);
    return index && items_[*index].kind == Item::Kind::time;
}

D2D1_RECT_F SettingsWindow::column_rect(std::size_t index, int column) const {
    const D2D1_RECT_F panel = list_rect(index);
    const float left = panel.left + 6 + column * (kColumn + 4);
    return rect(left, panel.top + 4, left + kColumn, panel.bottom - 4);
}

int SettingsWindow::picker_row(std::size_t index, D2D1_POINT_2F at, int& column) const {
    for (column = 0; column < picker_columns(); ++column) {
        const D2D1_RECT_F r = column_rect(index, column);
        if (!inside(r, at)) continue;
        if (at.y < r.top + kColumnArrow) return -2;
        if (at.y >= r.bottom - kColumnArrow) return -3;
        const int row = static_cast<int>(std::floor((at.y - r.top - kColumnArrow + column_scroll_[column]) / kOption));
        return row >= 0 && row < time_rows(column, halves_) ? row : -1;
    }
    return -1;
}

void SettingsWindow::scroll_column(int column, float target) {
    const float hidden = (time_rows(column, halves_) - kPickerRows) * kOption;
    column_scroll_[column] = hidden > 0 ? std::clamp(target, 0.0f, hidden) : hidden / 2;  // a short one in the middle
    InvalidateRect(window_, nullptr, FALSE);
}

// Each column applies as it is chosen; choosing in the last one closes the panel.
void SettingsWindow::pick_time(std::size_t index, int column, int row) {
    const Item item = items_[index];  // the callback rebuilds the rows
    const int minute = with_time_row(item.selected, column, row, halves_);
    if (minute != item.selected && item.changed) item.changed(minute);
    refresh();
}

void SettingsWindow::draw_picker(std::size_t index) {
    const Palette colors = palette(light_, backdrop_);
    for (int column = 0; column < picker_columns(); ++column) {
        const int rows = time_rows(column, halves_), chosen = time_row(items_[index].selected, column, halves_);
        const D2D1_RECT_F r = column_rect(index, column);
        const float centre = (r.left + r.right) / 2, scroll = column_scroll_[column];
        const auto arrow = [&](float middle, float point) {
            canvas_.line({centre - 5, middle - 2.5f * point}, {centre, middle + 2.5f * point}, colors.secondary, 1.6f);
            canvas_.line({centre, middle + 2.5f * point}, {centre + 5, middle - 2.5f * point}, colors.secondary, 1.6f);
        };
        if (rows > kPickerRows) {
            arrow(r.top + kColumnArrow / 2, -1);
            arrow(r.bottom - kColumnArrow / 2, 1);
        }
        canvas_.clip(rect(r.left, r.top + kColumnArrow, r.right, r.bottom - kColumnArrow));
        for (int value = 0; value < rows; ++value) {
            const float top = r.top + kColumnArrow + value * kOption - scroll;
            if (top + kOption < r.top || top > r.bottom) continue;
            const D2D1_RECT_F cell = rect(r.left + 4, top + 2, r.right - 4, top + kOption - 2);
            const bool on = value == chosen;
            if (on) canvas_.fill(cell, 6, colors.high);
            else if (picker_hover_ == column * 100 + value) canvas_.fill(cell, 6, colors.hover);
            const int number = halves_ && !column && !value ? 12 : value;
            const std::wstring text = column == 2 ? half_text(value != 0)
                : (number < 10 && (column || !halves_) ? L"0" : L"") + std::to_wstring(number);
            canvas_.text(text, cell, on ? Canvas::Font::strong : Canvas::Font::text, on ? D2D1::ColorF(0x1B1B1F) : colors.text,
                         Canvas::Align::center);
        }
        canvas_.unclip();
        if (picker_column_ == column) canvas_.outline(rect(r.left + 2, r.top + 2, r.right - 2, r.bottom - 2), 8, colors.track, 1);
    }
}

void SettingsWindow::open_list(std::size_t index) {
    expanded_ = items_[index].id;
    closing_.clear();
    list_.set(0);
    list_.aim(1, GetTickCount64(), ms(kListMs));
    list_hover_ = -1;
    if (items_[index].kind != Item::Kind::time) return;  // laid out with the page
    picker_column_ = 0;
    picker_hover_ = -1;
    halves_ = clock_has_halves();
    for (int column = 0; column < picker_columns(); ++column) {
        scroll_column(column, (time_row(items_[index].selected, column, halves_) - kPickerRows / 2) * kOption);
    }
}

void SettingsWindow::hide_rows() {
    std::erase_if(items_, [this](const Item& item) { return !item.under.empty() && item.under != expanded_; });
}

void SettingsWindow::close_list() {
    if (expanded_.empty()) return;
    closing_ = expanded_;
    expanded_.clear();
    hide_rows();
    list_.aim(0, GetTickCount64(), ms(kListMs));
    layout();
    animate();
}

void SettingsWindow::choose(std::size_t index, int option) {
    const Item item = items_[index];  // the callback rebuilds the rows
    if (item.kind == Item::Kind::field) leave_field();  // found: what was typed is done with
    if (!item.stays) close_list();
    if (option >= 0 && option < static_cast<int>(item.options.size()) && (option != item.selected || item.stays) && item.changed) {
        item.changed(option);
    }
    refresh();
}

std::optional<SettingsWindow::BarShape> SettingsWindow::bar_shape(Bar which) const {
    BarShape bar;
    float left = 0, top = 0, bottom = 0;
    if (which == Bar::page) {
        left = width_ - kBarWidth - 1, top = 60, bottom = height_ - 2;
        bar.visible = height_, bar.content = content_height_, bar.scroll = page_scroll();
    }
    if (bar.content <= bar.visible) return std::nullopt;
    bar.up = rect(left, top, left + kBarWidth, top + kArrow);
    bar.down = rect(left, bottom - kArrow, left + kBarWidth, bottom);
    bar.track = rect(left, bar.up.bottom + 2, left + kBarWidth, bar.down.top - 2);
    return bar;
}

SettingsWindow::Bar SettingsWindow::bar_at(D2D1_POINT_2F at) const {
    if (popup()) return Bar::none;  // it lies over the page and its scrollbar
    const Bar which = Bar::page;
    const auto bar = bar_shape(which);
    return bar && inside(rect(bar->up.left, bar->up.top, bar->up.right, bar->down.bottom), at) ? which : Bar::none;
}

// A thin thumb at rest; with the pointer on it, wider and with arrows.
void SettingsWindow::draw_bar(Bar which) {
    const auto bar = bar_shape(which);
    if (!bar) return;
    const Palette colors = palette(light_, backdrop_);
    const bool hot = bar_hover_ == which || bar_held_ == which;
    const Thumb thumb = scroll_thumb(bar->track.top, bar->track.bottom - bar->track.top, bar->visible, bar->content, bar->scroll);
    const float centre = (bar->track.left + bar->track.right) / 2, half = hot ? 4.0f : 2.0f;
    canvas_.fill(rect(centre - half, thumb.top, centre + half, thumb.top + thumb.length), half,
                 hot ? colors.secondary : colors.track);
    if (!hot) return;
    const auto arrow = [&](const D2D1_RECT_F& box, float point) {
        const float middle = (box.top + box.bottom) / 2;
        canvas_.line({centre - 4, middle - 2 * point}, {centre, middle + 2 * point}, colors.text, 1.6f);
        canvas_.line({centre, middle + 2 * point}, {centre + 4, middle - 2 * point}, colors.text, 1.6f);
    };
    arrow(bar->up, -1);
    arrow(bar->down, 1);
}

void SettingsWindow::move_bar(float target, bool gently) {
    if (gently) {
        scroll_to(target);
    } else {  // under the pointer: no easing
        scroll_target_ = std::clamp(target, 0.0f, std::max(0.0f, content_height_ - height_));
        scroll_.set(scroll_target_);
        InvalidateRect(window_, nullptr, FALSE);
    }
}

void SettingsWindow::step_bar() {
    move_bar(scroll_target_ + bar_direction_ * kRow, true);
}

void SettingsWindow::press_bar(Bar which, D2D1_POINT_2F at) {
    const auto bar = bar_shape(which);
    if (!bar) return;
    const Thumb thumb = scroll_thumb(bar->track.top, bar->track.bottom - bar->track.top, bar->visible, bar->content, bar->scroll);
    bar_held_ = which;
    bar_direction_ = 0;
    SetCapture(window_);
    if (at.y < bar->up.bottom || at.y >= bar->down.top) {
        bar_direction_ = at.y < bar->up.bottom ? -1 : 1;
        step_bar();
        SetTimer(window_, kScrollTimer, kRepeatDelayMs, nullptr);
    } else if (at.y >= thumb.top && at.y < thumb.top + thumb.length) {
        bar_grab_ = at.y - thumb.top;
    } else {  // beside the thumb: a screenful that way
        bar_grab_ = -1;
        const float screen = bar->visible * 0.85f;
        move_bar(bar->scroll + (at.y < thumb.top ? -screen : screen), true);
    }
}

void SettingsWindow::drag_bar(float y) {
    const auto bar = bar_shape(bar_held_);
    if (!bar || bar_direction_ != 0 || bar_grab_ < 0) return;
    move_bar(scroll_for_thumb(y - bar_grab_, bar->track.top, bar->track.bottom - bar->track.top, bar->visible,
                                         bar->content),
             false);
}

void SettingsWindow::release_bar() {
    if (bar_held_ == Bar::none) return;
    bar_held_ = Bar::none;
    bar_direction_ = 0;
    KillTimer(window_, kScrollTimer);
    InvalidateRect(window_, nullptr, FALSE);
}

void SettingsWindow::draw_list() {
    const auto now = GetTickCount64();
    if (expanded_.empty() && list_.done(now)) return;  // closed
    const auto index = find(expanded_.empty() ? closing_ : expanded_);
    if (!index || items_[*index].kind != Item::Kind::time) return;
    const float open = list_.at(now);
    const Palette colors = palette(light_, backdrop_);
    const D2D1_RECT_F list = list_rect(*index);
    auto back = colors.background;
    back.a = 1;
    const bool below = list.top >= placed_[*index].control.top - page_scroll();
    const float height = (list.bottom - list.top + 2) * open;
    canvas_.clip(below ? rect(list.left - 2, list.top - 1, list.right + 2, list.top - 1 + height)
                       : rect(list.left - 2, list.bottom + 1 - height, list.right + 2, list.bottom + 1));
    canvas_.fade(open);
    canvas_.fill(rect(list.left - 1, list.top - 1, list.right + 1, list.bottom + 1), 9, colors.track);
    canvas_.fill(list, 8, back);
    draw_picker(*index);
    canvas_.fade(1);
    canvas_.unclip();
}

float SettingsWindow::entrance(std::size_t row, std::uint64_t now) const {
    if (!animations_) return 1;
    return stagger(now - entered_, static_cast<int>(std::min<std::size_t>(row, kStaggered)), kRowDelay, kRowMs);
}

const std::wstring& SettingsWindow::choice_value(const Item& item, const D2D1_RECT_F& control) const {
    const std::wstring& chosen = item.selected >= 0 && item.selected < static_cast<int>(item.options.size()) ? item.options[item.selected] : item.value;
    const bool fits = item.value_short.empty() || canvas_.text_width(chosen, Canvas::Font::text) <= control.right - 34 - control.left;
    return fits ? chosen : item.value_short;
}

void SettingsWindow::draw_item(std::size_t index, std::uint64_t now, float rise) {
    const Palette colors = palette(light_, backdrop_);
    const Item& item = items_[index];
    const Placed& place = placed_[index];
    const float top = tops_.contains(item.id) ? tops_.at(item.id).at(now) : place.card.top;
    const float shift = -scroll_.at(now) + rise + top - place.card.top;  // pages come up into place
    const auto depth_of = [&](std::size_t i) {
        const auto found = depths_.find(items_[i].id);
        return found != depths_.end() ? found->second.at(now) : placed_[i].card.bottom - placed_[i].card.top + placed_[i].below;
    };
    const auto moved = [shift](D2D1_RECT_F r) {
        r.top += shift;
        r.bottom += shift;
        return r;
    };
    const D2D1_RECT_F card = moved(place.card);
    const float depth = depth_of(index);
    if (std::max(card.bottom, card.top + depth) < 0 || card.top > height_) return;
    // A row stays inside its card while the card opens or closes.
    struct Unclip {
        Canvas& canvas;
        bool on = false;
        ~Unclip() { if (on) canvas.unclip(); }
    } clipped{canvas_};
    if (item.joined && place.head != index) {
        const float head_top = tops_.at(items_[place.head].id).at(now) - scroll_.at(now) + rise;
        canvas_.clip(rect(card.left - 2, head_top, card.right + 2, std::max(head_top, head_top + depth_of(place.head))));
        clipped.on = true;
    }
    const auto control = moved(placed_[index].control), button = moved(placed_[index].button);
    const float hover = hovers_.contains(item.id) ? hovers_.at(item.id).at(now) : 0.0f;
    const auto text_color = item.enabled ? colors.text : colors.secondary;

    if (item.kind == Item::Kind::heading) {
        canvas_.text(item.label, rect(card.left + 4, card.top + 6, card.right, card.bottom), Canvas::Font::strong, colors.text);
        return;
    }
    if (item.kind == Item::Kind::banner) {
        const float middle = (card.top + card.bottom) / 2, words = card.left + (item.picture ? 4 + kLogo + 20 : 4);
        if (item.picture) canvas_.image(item.picture, rect(card.left + 4, middle - kLogo / 2, card.left + 4 + kLogo, middle + kLogo / 2));
        canvas_.text(item.label, rect(words, middle - 32, card.right, middle + 6), Canvas::Font::title, colors.text);
        canvas_.text(item.detail, rect(words, middle + 6, card.right, middle + 28), Canvas::Font::caption, colors.secondary);
        return;
    }
    if (item.kind == Item::Kind::note) {
        const float indent = item.joined ? place.inset : 4.0f;
        canvas_.text(item.label, rect(card.left + indent, card.top + 2, card.right - (item.joined ? 16.0f : 4.0f), card.bottom), item.reading ? Canvas::Font::text : Canvas::Font::caption,
                     item.reading ? colors.text : colors.secondary, Canvas::Align::leading, true);
        return;
    }

    if (!item.joined) {
        auto back = colors.card;
        back.a += hover * 0.04f;
        auto whole = card;
        whole.bottom = card.top + depth;
        canvas_.fill(whole, 8, back);
        // What opens under the row lies a little deeper.
        if (depth > kRow + 1) {
            canvas_.clip(rect(whole.left, card.top + kRow, whole.right, whole.bottom));
            canvas_.fill(whole, 8, D2D1::ColorF(0x000000, light_ ? 0.035f : 0.16f));
            canvas_.unclip();
        }
        if (item.icon) {
            const bool open = item.fold == 2 || expanded_ == item.id;
            canvas_.glyph(item.icon, {card.left + 28, card.top + kRow / 2}, 18, open ? colors.high : text_color);
        }
    } else {
        auto edge = colors.track;
        edge.a *= 0.55f;
        if (item.id != carried_) canvas_.line({card.left, card.top}, {card.right, card.top}, edge, 1);
        if (hover > 0 && item.id != carried_ && !item.grid && (item.fold || item.kind == Item::Kind::choice || item.kind == Item::Kind::toggle || item.kind == Item::Kind::place)) {
            auto back = colors.hover;
            back.a *= 0.5f * hover;
            canvas_.fill(rect(card.left + 4, card.top + 4, card.right - 4, card.top + kRow - 4), 6, back);
        }
    }
    // The picture of a joined row stands where the words of the other rows begin.
    const float words_left = card.left + place.inset + (item.joined && (item.icon || item.picture) ? kPicture + 10 : 0);
    const float picture_left = card.left + place.inset;
    if (item.joined && item.icon && !item.picture) canvas_.glyph(item.icon, {picture_left + kPicture / 2, card.top + kRow / 2}, 18, colors.secondary);
    if (item.picture) canvas_.image(item.picture, rect(picture_left, card.top + (kRow - kPicture) / 2, picture_left + kPicture, card.top + (kRow + kPicture) / 2));
    if (item.id == carried_) canvas_.fill(rect(card.left + 4, card.top + 2, card.right - 4, card.top + kRow - 2), 8, D2D1::ColorF(light_ ? 0xFFFFFF : 0x3A3A3F));
    if (focus_ == static_cast<int>(index)) canvas_.outline(rect(card.left + 1, card.top + 1, card.right - 1, item.grid ? card.bottom - 1 : card.top + kRow - 1), 8, colors.high);
    if (item.grid) return draw_tiles(index, card);
    if (item.kind == Item::Kind::strip) {
        for (int i = 0; i < static_cast<int>(item.pictures.size()); ++i) {
            const float x = card.left + place.inset + i % place.columns * item.picture_width, y = card.top + 12 + i / place.columns * item.picture_height;
            canvas_.image(item.pictures[i], rect(x, y, x + item.picture_width, y + item.picture_height));
        }
        return;
    }

    if (item.kind == Item::Kind::colour) {
        if (!item.pictures.empty()) canvas_.image(item.pictures.front(), control);
        const D2D1_POINT_2F at{control.left + item.across * (control.right - control.left), control.top + item.down * (control.bottom - control.top)};
        canvas_.circle(at, 11, D2D1::ColorF(0x000000, 0.45f));
        canvas_.circle(at, 10, D2D1::ColorF(0xFFFFFF));
        canvas_.circle(at, 7, D2D1::ColorF(item.colour));
        // Now above, before below.
        const float middle = (button.top + button.bottom) / 2;
        const auto swatch = [&](const D2D1_RECT_F& area, unsigned colour, const std::wstring& words) {
            canvas_.fill(area, 8, D2D1::ColorF(colour));
            canvas_.outline(area, 8, colors.track, 1);
            const unsigned light = (colour >> 16 & 0xFF) * 299 + (colour >> 8 & 0xFF) * 587 + (colour & 0xFF) * 114;
            canvas_.text(words, area, Canvas::Font::caption, D2D1::ColorF(light > 140'000 ? 0x000000 : 0xFFFFFF), Canvas::Align::center);
        };
        if (item.options.size() > 3) {
            swatch(rect(button.left, button.top, button.right, middle - 4), item.colour, item.options[2]);
            swatch(rect(button.left, middle + 4, button.right, button.bottom), item.colour_before, item.options[3]);
        }
        return;
    }

    if (item.kind == Item::Kind::segments) {
        canvas_.fill(control, 8, colors.hover);
        const float pill = picks_.contains(item.id) ? picks_.at(item.id).at(now) : static_cast<float>(item.selected);
        auto [cells, area, arrows] = segment_cells(index, pill);
        if (cells.empty()) return;
        const float drop = control.top - place.control.top;
        for (auto& cell : cells) cell = rect(cell.left + 3, cell.top + drop + 3, cell.right - 3, cell.bottom + drop - 3);
        const float edge = arrows ? 0.0f : 2.0f;
        canvas_.clip(rect(area.left + edge, control.top, area.right - edge, control.bottom));
        const int from = std::clamp(static_cast<int>(pill), 0, static_cast<int>(cells.size()) - 1), to = std::min(from + 1, static_cast<int>(cells.size()) - 1);
        const float part = std::clamp(pill - from, 0.0f, 1.0f);
        canvas_.fill(rect(cells[from].left + (cells[to].left - cells[from].left) * part, cells[from].top, cells[from].right + (cells[to].right - cells[from].right) * part,
                          cells[from].bottom), 6, colors.high);
        for (std::size_t o = 0; o < cells.size(); ++o) {
            const bool chosen = static_cast<int>(o) == item.selected;
            canvas_.text(item.options[o], cells[o], item.glyphs ? Canvas::Font::icon : chosen ? Canvas::Font::strong : Canvas::Font::text,
                         chosen ? D2D1::ColorF(0x1B1B1F) : colors.text, Canvas::Align::center);
        }
        canvas_.unclip();
        if (!arrows) return;
        // To the one before and the one after; pale at the ends.
        for (const int step : {-1, 1}) {
            const auto spot = step < 0 ? rect(control.left + 3, control.top + 3, area.left - 3, control.bottom - 3) : rect(area.right + 3, control.top + 3, control.right - 3, control.bottom - 3);
            const bool possible = step < 0 ? item.selected > 0 : item.selected + 1 < static_cast<int>(cells.size());
            if (possible && hovered_ == item.id && arrow_hover_ == step) canvas_.fill(spot, 6, colors.track);
            auto ink = colors.text;
            if (!possible) ink.a *= 0.3f;
            const D2D1_POINT_2F middle{(spot.left + spot.right) / 2, (spot.top + spot.bottom) / 2};
            canvas_.turned_text(L"\uE70D", spot, Canvas::Font::icon, ink, middle, (step < 0) != rtl_ ? 90.0f : -90.0f);
        }
        return;
    }

    float label_right = card.right - 16;
    if (item.kind == Item::Kind::slider) label_right = control.left - 12;
    else if (item.kind == Item::Kind::choice) {
        // A short value leaves its room to the words.
        const float value = item.views && item.selected >= 0 ? kPreviewWidth + 8 : canvas_.text_width(choice_value(item, control), Canvas::Font::text);
        label_right = std::max(control.left, control.right - 34 - value) - 12;
    } else if (item.kind == Item::Kind::toggle || item.kind == Item::Kind::field ||
             item.kind == Item::Kind::time || item.kind == Item::Kind::place) label_right = control.left - 12;
    else if (item.kind == Item::Kind::key && (item.clicked || capturing_ == item.id)) label_right = control.left - 12;
    else label_right = button.left - 12;
    if (item.preview) {
        const float middle = (button.top + button.bottom) / 2;
        const auto view = rect(label_right - kPreviewWidth, middle - kPreviewHeight / 2, label_right, middle + kPreviewHeight / 2);
        canvas_.image(item.preview, view);
        canvas_.outline(view, 5, colors.track, 1.0f);
        label_right -= kPreviewWidth + 12;
    }
    std::wstring detail = hint_id_ == item.id ? hint_ : item.detail;
    if (capturing_ == item.id && hint_id_ != item.id) {
        const std::wstring owner = chosen_key_ && item.key_owner ? item.key_owner(*chosen_key_) : L"";
        detail = !chosen_key_ ? text_.press_a_key : owner.empty() ? text_.key_ready : text_.key_taken + L" " + owner;
    }
    const float first_line = card.top + (detail.empty() ? 0.0f : -9.0f);
    canvas_.text(item.label, rect(words_left, first_line, label_right, first_line + kRow), Canvas::Font::text, text_color);
    if (!detail.empty()) {
        canvas_.text(detail, rect(words_left, card.top + 20, label_right, card.top + kRow), Canvas::Font::caption,
                     hint_id_ == item.id ? colors.high : colors.secondary);
    }

    const D2D1_COLOR_F danger_fill = D2D1::ColorF(0xD13438), on_danger = D2D1::ColorF(0xFFFFFF);
    const auto draw_button = [&](const D2D1_RECT_F& r, const std::wstring& label, bool primary, bool removes = false) {
        auto fill = primary ? mix(colors.high, colors.sun, hover) : colors.hover;
        if (removes) fill = mix(fill, danger_fill, hover);
        else if (!primary) fill.a *= 1.0f + hover;
        canvas_.fill(r, 6, fill);
        canvas_.text(label, r, Canvas::Font::text, primary ? D2D1::ColorF(0x1B1B1F) : removes ? mix(colors.danger, on_danger, hover) : text_color, Canvas::Align::center);
    };

    // Options under the row, only down to the next row of the card, which glides down and up again:
    // a closed list leaves nothing over it.
    const auto draw_open = [&](bool turning) {
        if (!place.columns || !turning) return;
        float floor = card.top + depth;
        if (index + 1 < items_.size() && items_[index + 1].joined) {
            floor = std::min(floor, tops_.at(items_[index + 1].id).at(now) - scroll_.at(now) + rise);
        }
        if (floor <= card.top + kRow + 1) return;
        canvas_.clip(rect(card.left, card.top, card.right, floor));
        draw_tiles(index, card);
        canvas_.unclip();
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
    case Item::Kind::place:
        canvas_.glyph(L'\uE76F', {(control.left + control.right) / 2, (control.top + control.bottom) / 2}, 16, item.id == carried_ ? colors.high : colors.secondary);
        break;
    case Item::Kind::choice: {
        // The value and an arrow; the options open under the row.
        const bool turning = expanded_ == item.id || (expanded_.empty() && closing_ == item.id);
        const std::wstring& shown = choice_value(item, control);
        const bool named = !item.value_short.empty() && expanded_ == item.id;  // the rows under it say it
        if (item.views && item.selected >= 0) {
            const float middle = (control.top + control.bottom) / 2;
            const auto view = rect(control.right - 42 - kPreviewWidth, middle - kPreviewHeight / 2, control.right - 42, middle + kPreviewHeight / 2);
            canvas_.image(item.views(item.selected), view);
            canvas_.outline(view, 5, colors.track, 1.0f);
        } else if (!shown.empty() && !named) {
            canvas_.text(shown, rect(control.left, control.top, control.right - 34, control.bottom),
                         Canvas::Font::text, expanded_ == item.id ? colors.high : colors.secondary, Canvas::Align::trailing);
        }
        canvas_.turned_text(L"\uE70D", rect(control.right - 29, control.top, control.right - 5, control.bottom), Canvas::Font::icon,
                            expanded_ == item.id ? colors.high : colors.secondary, {control.right - 17, (control.top + control.bottom) / 2},
                            turning ? 180 * list_.at(now) : 0);
        draw_open(turning);
        break;
    }
    case Item::Kind::slider: {
        const float middle = (control.top + control.bottom) / 2;
        const float level = levels_.contains(item.id) && dragging_ != item.id ? levels_.at(item.id).at(now) : item.level;
        const float at = control.left + (control.right - control.left) * level / 100.0f;
        const auto end = mix(colors.low, colors.high, level / 100.0f);
        canvas_.line({control.left, middle}, {control.right, middle}, colors.track, 6);
        canvas_.gradient({control.left, middle}, {at, middle}, colors.low, end, 6);
        auto glow = end;
        glow.a = 0.15f + 0.2f * hover;
        canvas_.circle({at, middle}, 12 + 3 * hover, glow);
        canvas_.circle({at, middle}, 9 + hover, colors.thumb);
        canvas_.circle({at, middle}, 4, end);
        canvas_.text(percent_text(item.level), rect(control.right + 10, card.top, control.right + 56, card.top + kRow),
                     Canvas::Font::strong, colors.secondary, Canvas::Align::trailing);
        if (!item.button.empty()) draw_button(button, item.button, false);
        break;
    }
    case Item::Kind::action:
        if (item.progress >= 0) {
            const float middle = (button.top + button.bottom) / 2;
            const float end = button.left + 6 + (button.right - button.left - 6) * item.progress / 100;
            canvas_.fill(rect(button.left, middle - 3, button.right, middle + 3), 3, colors.track);
            canvas_.fill(rect(button.left, middle - 3, end, middle + 3), 3, colors.high);
        } else if (item.done) {
            canvas_.fill(button, 6, D2D1::ColorF(0x4CC38A));
            canvas_.text(item.button, button, Canvas::Font::text, D2D1::ColorF(0x1B1B1F), Canvas::Align::center);
        } else if (!item.fold) {
            draw_button(button, item.button, !item.quiet, item.removes && item.enabled);
        } else {
            const float turned = switches_.contains(item.id) ? switches_.at(item.id).at(now) : item.fold == 2 ? 1.0f : 0.0f;
            canvas_.turned_text(L"\uE70D", button, Canvas::Font::icon, item.fold == 2 ? colors.high : colors.secondary,
                                {(button.left + button.right) / 2, (button.top + button.bottom) / 2}, 180 * turned);
        }
        break;
    case Item::Kind::time:
        canvas_.fill(control, 6, colors.hover);
        if (expanded_ == item.id) canvas_.outline(control, 6, colors.high);
        canvas_.text(item.value, rect(control.left + 14, control.top, control.right - 34, control.bottom), Canvas::Font::strong,
                     text_color);
        canvas_.glyph(L'\uE823', {control.right - 19, (control.top + control.bottom) / 2}, 14, colors.secondary);
        break;
    case Item::Kind::key:
        if (capturing_ == item.id) {
            const auto parts = capture_parts(item);
            canvas_.clip(control);
            float left = control.right;
            for (const std::wstring& name : parts) left -= chip_width(name) + (&name == &parts.front() ? 0 : kChipGap);
            for (const std::wstring& name : parts) {
                const auto cap = rect(left, control.top, left + chip_width(name), control.bottom);
                canvas_.fill(cap, 6, colors.hover);
                canvas_.outline(rect(cap.left + 0.5f, cap.top + 0.5f, cap.right - 0.5f, cap.bottom - 0.5f), 6, chosen_key_ && !shown_modifiers_ ? colors.high : colors.track, 1.0f);
                canvas_.text(name, cap, Canvas::Font::strong, text_color, Canvas::Align::center);
                left = cap.right + kChipGap;
            }
            if (parts.empty()) {  // waiting for the first key
                canvas_.outline(rect(control.left + 0.5f, control.top + 0.5f, control.right - 0.5f, control.bottom - 0.5f), 6, colors.high, 1.0f);
                canvas_.text(L"\u2026", control, Canvas::Font::strong, colors.secondary, Canvas::Align::center);
            }
            canvas_.unclip();
            draw_button(button, text_.cancel, false);
            if (chosen_key_) draw_button(rect(place.save.left, button.top, place.save.right, button.bottom), text_.save, true);
            break;
        }
        if (item.clicked) {
            // The key as a chip; its cross takes it away.
            canvas_.fill(control, 17, colors.hover);
            canvas_.text(item.value, rect(control.left + 14, control.top, control.right - kRemove, control.bottom),
                         Canvas::Font::strong, text_color);
            const D2D1_POINT_2F cross{control.right - 17, (control.top + control.bottom) / 2};
            const D2D1_POINT_2F at{pointer_.x, pointer_.y};
            const bool over = inside(rect(control.right - kRemove, control.top, control.right, control.bottom), at);
            canvas_.circle(cross, 11, over ? danger_fill : D2D1::ColorF(danger_fill.r, danger_fill.g, danger_fill.b, 0.28f));
            canvas_.glyph(L'\uE711', cross, 10, over ? on_danger : colors.danger);
        }
        draw_button(button, item.button, false);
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
        draw_open(expanded_ == item.id || (expanded_.empty() && closing_ == item.id));
        break;
    }
    default:
        break;
    }
}

void SettingsWindow::draw_tiles(std::size_t index, D2D1_RECT_F card) {
    const Palette colors = palette(light_, backdrop_);
    const Item& item = items_[index];
    const float shift = card.top - placed_[index].card.top;
    for (int o = 0; o < static_cast<int>(item.options.size()); ++o) {
        D2D1_RECT_F tile = tile_rect(index, o);
        tile.top += shift;
        tile.bottom += shift;
        if (tile.bottom < 0 || tile.top > height_) continue;
        const bool results = item.kind == Item::Kind::field;
        const bool marked = !item.marks.empty();
        const bool chosen = marked ? item.marks[o] : !results && o == (item.grid ? item.selected : std::max(item.selected, 0));
        const bool pointed = o == list_hover_ && (!item.grid || focus_ == static_cast<int>(index) || hovered_ == item.id);
        if (item.views || !item.colours.empty()) {
            if (item.views) canvas_.image(item.views(o), tile);
            else canvas_.fill(tile, 5, D2D1::ColorF(item.colours[o]));
            // Always an edge: a dark colour would be lost on a dark card.
            canvas_.outline(tile, 5, chosen ? colors.high : pointed ? colors.text : colors.track, chosen ? 3.0f : pointed ? 1.5f : 1.0f);
            continue;
        }
        if (marked) {
            // A card that is on or off: the tick says it without the colour too.
            auto back = colors.hover;
            if (pointed) back.a *= 2;
            canvas_.fill(tile, 8, back);
            canvas_.outline(rect(tile.left + 1, tile.top + 1, tile.right - 1, tile.bottom - 1), 8, chosen ? colors.high : colors.track, chosen ? 2.0f : 1.0f);
            const float middle = (tile.top + tile.bottom) / 2;
            canvas_.glyph(L'\uE7F4', {tile.left + 24, middle}, 18, chosen ? colors.high : colors.secondary);
            canvas_.text(item.options[o], rect(tile.left + 44, tile.top, tile.right - 34, tile.bottom), chosen ? Canvas::Font::strong : Canvas::Font::text, colors.text);
            if (chosen) canvas_.glyph(L'\uE73E', {tile.right - 20, middle}, 14, colors.high);
            continue;
        }
        auto back = colors.hover;
        if (pointed) back.a *= 2;
        canvas_.fill(tile, 7, chosen ? colors.high : back);
        float from = tile.left + 10;
        if (o < static_cast<int>(item.pictures.size()) && item.pictures[o]) {
            const float middle = (tile.top + tile.bottom) / 2, words = canvas_.text_width(item.options[o], Canvas::Font::strong);
            const float start = std::max(from, (tile.left + tile.right - words - kPicture - 8) / 2);
            canvas_.image(item.pictures[o], rect(start, middle - kPicture / 2, start + kPicture, middle + kPicture / 2));
            from = start + kPicture + 8;
        }
        const bool pictured = results || from > tile.left + 10;
        canvas_.text(item.options[o], rect(from, tile.top, tile.right - 10, tile.bottom),
                     chosen ? Canvas::Font::strong : Canvas::Font::text, chosen ? D2D1::ColorF(0x1B1B1F) : colors.text,
                     pictured ? Canvas::Align::leading : Canvas::Align::center);
        if (pointed && chosen) canvas_.outline(tile, 7, colors.sun);
    }
}

D2D1_POINT_2F SettingsWindow::point(LPARAM lparam) const {
    float x = GET_X_LPARAM(lparam) * 96.0f / dpi_;
    if (rtl_) x = width_ - x;
    return {x, GET_Y_LPARAM(lparam) * 96.0f / dpi_};
}

std::optional<std::size_t> SettingsWindow::item_at(D2D1_POINT_2F at) const {
    if (at.x < side_ || at.y < kTitle - 12) return std::nullopt;
    const D2D1_POINT_2F content{at.x, at.y + page_scroll()};
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (interactive(items_[i]) && inside(placed_[i].card, content)) return i;
    }
    return std::nullopt;
}

// Only what a click would do something to lights up.
bool SettingsWindow::reacts(std::size_t index, D2D1_POINT_2F content) const {
    const Item& item = items_[index];
    const Placed& p = placed_[index];
    if (item.kind == Item::Kind::action) return item.fold || item.anywhere || inside(p.button, content);
    if (item.kind == Item::Kind::colour) return inside(p.control, content) || inside(p.button, content);
    if (item.kind == Item::Kind::key && capturing_ == item.id) return inside(p.button, content) || inside(p.save, content);
    if (item.kind == Item::Kind::key) return inside(p.button, content) || (item.clicked && inside(p.control, content));
    return true;
}

std::optional<std::size_t> SettingsWindow::find(const std::wstring& id) const {
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].id == id) return i;
    }
    return std::nullopt;
}

void SettingsWindow::show_page(int id) {
    for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
        if (pages_[i].id == id) return select_page(i);
    }
}

void SettingsWindow::show_row(int page, const std::wstring& id) {
    show_page(page);
    refresh();
    const auto index = find(id);
    if (!index) return;
    if (items_[*index].kind == Item::Kind::choice && !items_[*index].grid) open_list(*index);
    refresh();
    reveal(id);
}

void SettingsWindow::select_page(int page) {
    if (page == page_ || page < 0 || page >= static_cast<int>(pages_.size())) return;
    leave_field();
    stop_capture();
    page_ = page;
    page_id_ = pages_[page].id;
    expanded_.clear();
    offered_.clear();
    hovers_.clear();
    switches_.clear();
    edits_.clear();
    items_.clear();  // a new page comes in as a whole, not row by row
    appear_.clear();
    focus_ = -1;
    clicked_.clear();
    scroll_target_ = 0;
    scroll_.set(0);
    const auto now = GetTickCount64();
    selection_.aim(static_cast<float>(page), now, ms(kSlow));
    entered_ = now;
    picks_.clear();
    levels_.clear();
    closing_.clear();
    tops_.clear();
    depths_.clear();
    refresh();
}

void SettingsWindow::set_slider(std::size_t index, float x) {
    Item& item = items_[index];
    const D2D1_RECT_F control = placed_[index].control;
    const int level = std::clamp(static_cast<int>(std::lround((x - control.left) * 100 / (control.right - control.left))), 0, 100);
    if (level == item.level) return;
    item.level = level;
    if (item.says) item.detail = item.says(level);
    InvalidateRect(window_, nullptr, FALSE);
    if (const auto changed = item.changed) changed(level);  // may rebuild the rows
}

void SettingsWindow::set_colour(std::size_t index, D2D1_POINT_2F content) {
    Item& item = items_[index];
    const D2D1_RECT_F control = placed_[index].control;
    item.across = std::clamp((content.x - control.left) / (control.right - control.left), 0.0f, 1.0f);
    item.down = std::clamp((content.y - control.top) / (control.bottom - control.top), 0.0f, 1.0f);
    // Drawn when it is told, not for every step of the mouse: the whole page is drawn each time.
    const bool waiting = std::exchange(colour_waits_, true);
    if (GetTickCount64() - colour_told_ >= kColourMs) {
        tell_colour();
        UpdateWindow(window_);  // a fast mouse would leave no time for painting
        colour_told_ = GetTickCount64();
    } else if (!waiting) {
        SetTimer(window_, kColourTimer, kColourMs, nullptr);  // the last step, when the hand rests
    }
}

void SettingsWindow::tell_colour() {
    KillTimer(window_, kColourTimer);
    const auto index = find(dragging_);
    if (!std::exchange(colour_waits_, false) || !index) return;
    if (const auto pointed = items_[*index].pointed) pointed(items_[*index].across, items_[*index].down);
}

void SettingsWindow::change(const std::wstring& id, const std::function<void(Item&)>& edit) {
    const auto index = window_ ? find(id) : std::nullopt;
    if (!index) return;
    Item& item = items_[*index];
    edit(item);
    if (item.kind == Item::Kind::field && id != focused_field_) {
        TextEdit text(item.field_kind);
        text.set(item.value);
        edits_.insert_or_assign(id, std::move(text));
    }
    InvalidateRect(window_, nullptr, FALSE);
}

// All four arrows move in the field; Tab leaves it.
bool SettingsWindow::colour_key(int key) {
    if (focus_ < 0 || focus_ >= static_cast<int>(items_.size()) || items_[focus_].kind != Item::Kind::colour) return false;
    const Item item = items_[focus_];
    constexpr float kStep = 0.02f;
    const float across = key == VK_RIGHT ? kStep : key == VK_LEFT ? -kStep : 0, down = key == VK_DOWN ? kStep : key == VK_UP ? -kStep : 0;
    if ((!across && !down) || !item.pointed) return false;
    item.pointed(std::clamp(item.across + (rtl_ ? -across : across), 0.0f, 1.0f), std::clamp(item.down + down, 0.0f, 1.0f));
    if (item.released) item.released();
    refresh();
    return true;
}

void SettingsWindow::focus_field(const std::wstring& id) {
    if (focused_field_ == id) return;
    leave_field();
    focused_field_ = id;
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
        callback(text);
    }
}

void SettingsWindow::show_hint(const std::wstring& id, const std::wstring& text) {
    hint_id_ = id;
    hint_ = text;
    if (!window_) return;
    SetTimer(window_, kHintTimer, 4000, nullptr);
    InvalidateRect(window_, nullptr, FALSE);
}

void SettingsWindow::type(const std::wstring& text) {
    const auto edit = edits_.find(focused_field_);
    const auto index = find(focused_field_);
    if (edit == edits_.end() || !index) return;
    if (!edit->second.insert(text) && items_[*index].field_kind != FieldKind::text) {
        show_hint(focused_field_, items_[*index].field_kind == FieldKind::hex || items_[*index].field_kind == FieldKind::colour ? text_.hex_only : text_.numbers_only);
    }
    caret_on_ = true;
    close_list();  // the results no longer match the text
    InvalidateRect(window_, nullptr, FALSE);
}

void SettingsWindow::stop_capture() {
    if (capturing_.empty()) return;
    capturing_.clear();
    if (model_.capturing) model_.capturing(false);
    if (window_) refresh();
}

void SettingsWindow::save_capture() {
    const auto index = find(capturing_);
    if (!index || !chosen_key_) return;
    const auto captured = items_[*index].captured;  // the callback rebuilds the rows
    const KeyBinding chosen = *chosen_key_;
    capturing_.clear();
    hint_id_.clear();  // it was about a key that was not taken
    if (captured) captured(chosen);
    if (model_.capturing) model_.capturing(false);
    refresh();
}

std::vector<std::wstring> SettingsWindow::capture_parts(const Item& item) const {
    if (!item.key_parts) return {};
    return item.key_parts(shown_modifiers_ || !chosen_key_ ? KeyBinding{shown_modifiers_, 0} : *chosen_key_);
}

float SettingsWindow::chip_width(const std::wstring& name) const { return std::max(34.0f, canvas_.text_width(name, Canvas::Font::strong) + 20); }

namespace {

unsigned held_modifiers() {
    return (GetKeyState(VK_MENU) < 0 ? kAlt : 0) | (GetKeyState(VK_CONTROL) < 0 ? kControl : 0) |
           (GetKeyState(VK_SHIFT) < 0 ? kShift : 0) | (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0 ? kWin : 0);
}

}  // namespace

void SettingsWindow::captured_key(unsigned key, unsigned modifiers) {
    if (capturing_.empty()) return;
    if (key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU || key == VK_LWIN || key == VK_RWIN) return;
    if (!key) {  // shown while they go down; letting go leaves what was chosen
        if (!chosen_key_ || shown_modifiers_ || (modifiers & ~held_modifiers_)) shown_modifiers_ = modifiers;
        held_modifiers_ = modifiers;
        refresh();
        return;
    }
    if (key == VK_RETURN && !modifiers && chosen_key_) {
        save_capture();
        return;
    }
    const auto index = find(capturing_);
    if (!index) {
        stop_capture();
        return;
    }
    const Item item = items_[*index];
    std::optional<KeyBinding> binding;
    if (!modifiers && (key == VK_DELETE || key == VK_BACK)) {
        if (std::exchange(chosen_key_, std::nullopt)) {  // first what was only just pressed
            refresh();
            return;
        }
    } else if (key != VK_ESCAPE) {
        binding = KeyBinding{modifiers, key};
        if (is_reserved(*binding)) {
            show_hint(item.id, text_.reserved);
            return;
        }
        // A bare letter, digit or editing key would be taken away from every program.
        const bool typing = (key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z') || (key >= VK_SPACE && key <= VK_DOWN) ||
                            key == VK_RETURN || key == VK_TAB || key == VK_DELETE || key == VK_BACK || key == VK_MBUTTON;  // every program uses it
        if (typing && (modifiers & (kAlt | kControl | kWin)) == 0) {
            show_hint(item.id, text_.needs_modifier);
            return;
        }
        chosen_key_ = binding;
        held_modifiers_ = modifiers;
        shown_modifiers_ = 0;
        if (hint_id_ == item.id) hint_id_.clear();
        refresh();
        return;
    }
    capturing_.clear();
    if (key != VK_ESCAPE && item.captured) item.captured(binding);
    if (model_.capturing) model_.capturing(false);
    refresh();
}

void SettingsWindow::activate(std::size_t index, D2D1_POINT_2F at) {
    const Item item = items_[index];  // callbacks rebuild the rows
    if (!item.enabled || item.grid) return;
    switch (item.kind) {
    case Item::Kind::toggle:
        if (item.toggled) item.toggled(!item.on);
        break;
    case Item::Kind::time:
    case Item::Kind::choice:
        if (expanded_ == item.id) close_list();
        else open_list(index);
        break;
    case Item::Kind::segments: {
        const auto [cells, control, arrows] = segment_cells(index, static_cast<float>(item.selected));
        const int step = segment_arrow(index, at);
        int option = step ? item.selected + step : -1;
        for (int o = 0; o < static_cast<int>(cells.size()); ++o) {
            if (at.x >= std::max(cells[o].left, control.left) && at.x < std::min(cells[o].right, control.right)) option = o;
        }
        if (option >= 0 && option < static_cast<int>(item.options.size()) && option != item.selected && item.changed) item.changed(option);
        break;
    }
    case Item::Kind::action:
        if (item.clicked) item.clicked();
        break;
    case Item::Kind::colour:
        break;
    case Item::Kind::key:
        if (capturing_ == item.id) {
            stop_capture();
        } else {
            stop_capture();
            capturing_ = item.id;
            chosen_key_.reset();
            shown_modifiers_ = held_modifiers_ = 0;
            if (model_.capturing) model_.capturing(true);
        }
        break;
    default:
        break;
    }
    refresh();
    if (item.fold == 1 || expanded_ == item.id) reveal(item.id);
}

std::pair<std::size_t, std::size_t> SettingsWindow::places(std::size_t index) const {
    std::size_t first = index, last = index;
    while (first > 0 && items_[first - 1].kind == Item::Kind::place) --first;
    while (last + 1 < items_.size() && items_[last + 1].kind == Item::Kind::place) ++last;
    return {first, last};
}

bool SettingsWindow::move_place(std::size_t index, int to) {
    const auto [first, last] = places(index);
    const auto changed = items_[index].changed;  // the callback rebuilds the rows
    if (!changed || to == items_[index].selected || to < 0 || to > static_cast<int>(last - first)) return false;
    changed(to);
    refresh();
    return true;
}

// The row follows the pointer; as soon as it covers half of another, the two change places.
void SettingsWindow::carry(float y) {
    const auto index = find(carried_);
    if (!index) return;
    const auto [first, last] = places(*index);
    const float start = placed_[first].card.top, end = placed_[last].card.top;
    const float top = std::clamp(y - carry_grab_, start, end);
    tops_[carried_].set(top);
    if (last > first) move_place(*index, static_cast<int>(std::lround((top - start) * (last - first) / (end - start))));
    InvalidateRect(window_, nullptr, FALSE);
}

void SettingsWindow::click(D2D1_POINT_2F at, bool shift) {
    if (asking_) {
        if (const int button = question_button_at(at); button >= 0) answer(button == 1);
        return;
    }
    if (const Bar bar = bar_at(at); bar != Bar::none) {
        press_bar(bar, at);
        animate();
        return;
    }
    // An open list takes the click: an entry chooses, anything else only closes it.
    if (const auto open = popup()) {
        if (picker_open()) {
            int column = 0;
            const int row = picker_row(*open, at, column);
            if (!inside(list_rect(*open), at)) {
                close_list();
                return;
            }
            if (column >= picker_columns()) return;
            picker_column_ = column;
            const float scroll = column_scroll_[column];
            if (row == -2 || row == -3) {
                scroll_column(column, scroll + (row == -2 ? -kOption : kOption) * 3);
            } else if (row >= 0) {
                pick_time(*open, column, row);
                if (column == picker_columns() - 1) close_list();
            }
            return;
        }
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
    clicked_ = item.id;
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
    } else if (item.kind == Item::Kind::colour) {
        if (inside(p.control, content)) {
            dragging_ = item.id;
            SetCapture(window_);
            set_colour(*index, content);
        } else if (inside(rect(p.button.left, (p.button.top + p.button.bottom) / 2, p.button.right, p.button.bottom), content)) {
            if (const auto back = item.clicked) back();
            refresh();
            return;
        }
    } else if (item.kind == Item::Kind::field) {
        if (const int tile = tile_at(*index, content); tile >= 0) {
            choose(*index, tile);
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
        if (capturing_ == item.id) {
            if (chosen_key_ && inside(p.save, content)) save_capture();
            else if (inside(p.button, content)) stop_capture();
        } else if (item.clicked && inside(rect(p.control.right - kRemove, p.control.top, p.control.right, p.control.bottom), content)) {
            const auto remove = item.clicked;  // both of these rebuild the rows
            stop_capture();
            remove();
            refresh();
        } else if (inside(p.button, content)) {
            activate(*index, content);
        }
    } else if (item.kind == Item::Kind::action) {
        if (reacts(*index, content)) activate(*index, content);
    } else if (item.kind == Item::Kind::place) {
        carried_ = item.id;
        carry_grab_ = content.y - p.card.top;
        SetCapture(window_);
    } else if (item.kind == Item::Kind::segments) {
        if (inside(p.control, content)) activate(*index, content);
    } else if (const int tile = tile_at(*index, content); tile >= 0) {
        choose(*index, tile);
    } else if (item.kind == Item::Kind::choice && item.id == expanded_ && content.y > p.card.top + kRow) {
        return;  // between the tiles
    } else {
        activate(*index, content);
    }
    animate();
}

bool SettingsWindow::grid_key(int key) {
    if (!expanded_.empty() || focus_ < 0 || focus_ >= static_cast<int>(items_.size()) || !items_[focus_].grid) return false;
    const Item& item = items_[focus_];
    const int count = static_cast<int>(item.options.size());
    int at = list_hover_ >= 0 && list_hover_ < count ? list_hover_ : std::max(item.selected, 0);
    if (key == VK_RETURN || key == VK_SPACE) {
        choose(focus_, at);
        return true;
    }
    const int line = placed_[focus_].columns;
    const int step = key == VK_DOWN ? line : key == VK_UP ? -line : key == VK_RIGHT ? (rtl_ ? -1 : 1) : key == VK_LEFT ? (rtl_ ? 1 : -1) : 0;
    if (!step || at + step < 0 || at + step >= count) return key == VK_LEFT || key == VK_RIGHT;  // up and down leave it
    list_hover_ = at + step;
    const D2D1_RECT_F tile = tile_rect(focus_, list_hover_);
    if (tile.top - scroll_target_ < kTitle) scroll_to(tile.top - kTitle);
    else if (tile.bottom - scroll_target_ > height_) scroll_to(tile.bottom - height_ + kPad);
    animate();
    InvalidateRect(window_, nullptr, FALSE);
    return true;
}

void SettingsWindow::key_down(int key) {
    if (asking_) return question_key(key);
    const bool control = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
    if (!capturing_.empty()) {
        captured_key(static_cast<unsigned>(key), held_modifiers());
        return;
    }
    if (picker_open()) {
        const std::size_t index = *find(expanded_);
        const int count = time_rows(picker_column_, halves_);
        const int value = time_row(items_[index].selected, picker_column_, halves_);
        if (key == VK_DOWN || key == VK_UP) {
            const int next = (value + (key == VK_DOWN ? 1 : count - 1)) % count;
            scroll_column(picker_column_, (next - kPickerRows / 2) * kOption);
            pick_time(index, picker_column_, next);
        } else if (key == VK_LEFT || key == VK_RIGHT) {
            picker_column_ = (picker_column_ + (key == VK_RIGHT ? 1 : picker_columns() - 1)) % picker_columns();
            InvalidateRect(window_, nullptr, FALSE);
        } else if (key == VK_RETURN || key == VK_SPACE || key == VK_ESCAPE || key == VK_TAB) {
            close_list();
        }
        return;
    }
    const auto open = find(expanded_);
    if (open && items_[*open].kind == Item::Kind::field) {  // results: the arrows walk through them, the rest still types
        const int count = static_cast<int>(items_[*open].options.size());
        if (key == VK_DOWN || key == VK_UP) {
            list_hover_ = std::clamp(list_hover_ + (key == VK_DOWN ? 1 : -1), 0, count - 1);
            InvalidateRect(window_, nullptr, FALSE);
            return;
        }
        if (key == VK_RETURN && list_hover_ >= 0) return choose(*open, list_hover_);
        if (key == VK_ESCAPE) return close_list();
        if (key == VK_TAB) close_list();
    } else if (open) {
        const int count = static_cast<int>(items_[*open].options.size());
        if (items_[*open].kind == Item::Kind::choice && (key == VK_DOWN || key == VK_UP || key == VK_LEFT || key == VK_RIGHT)) {
            const int line = std::max(placed_[*open].columns, 1);
            const int step = key == VK_DOWN ? line : key == VK_UP ? -line : (key == VK_RIGHT) != rtl_ ? 1 : -1;
            if (list_hover_ < 0) list_hover_ = std::max(items_[*open].selected, 0);
            else if (list_hover_ + step >= 0 && list_hover_ + step < count) list_hover_ += step;
            InvalidateRect(window_, nullptr, FALSE);
        } else if (key == VK_RETURN || key == VK_SPACE) {
            choose(*open, list_hover_);  // nothing pointed at: it only closes
        } else if (key == VK_ESCAPE || key == VK_TAB) {
            close_list();
        }
        return;
    }
    if (!focused_field_.empty() && key != VK_TAB) {
        const auto found = edits_.find(focused_field_);
        if (found == edits_.end()) return;
        TextEdit& edit = found->second;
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
    if (control && focus_ >= 0 && focus_ < static_cast<int>(items_.size()) && (key == VK_UP || key == VK_DOWN) && items_[focus_].kind == Item::Kind::place) {
        const std::wstring id = items_[focus_].id;
        move_place(focus_, items_[focus_].selected + (key == VK_DOWN ? 1 : -1));
        if (const auto index = find(id)) focus_ = static_cast<int>(*index);
        animate();
        return;
    }
    if (focused_field_.empty() && (grid_key(key) || colour_key(key))) return;
    if (key == VK_TAB || (focus_ >= 0 && (key == VK_UP || key == VK_DOWN))) {
        list_hover_ = -1;
        const bool back = key == VK_UP || (key == VK_TAB && shift);
        const int count = static_cast<int>(items_.size());
        if (!count) return;
        int next = focus_;
        if (const auto clicked = find(clicked_); next < 0 && clicked) next = static_cast<int>(*clicked);
        if (next < 0 && back) next = 0;
        for (int step = 0; step < count; ++step) {
            next = (next + (back ? -1 : 1) + count) % count;
            if (interactive(items_[next])) break;
        }
        const std::wstring id = items_[next].id;
        clicked_.clear();
        leave_field();  // saves what was typed, which may add or remove rows
        const auto index = find(id);
        focus_ = index ? static_cast<int>(*index) : -1;
        if (focus_ >= 0) {
            if (items_[focus_].kind == Item::Kind::field) {
                focus_field(id);
                if (const auto edit = edits_.find(id); edit != edits_.end()) edit->second.select_all();
            }
            const D2D1_RECT_F card = placed_[focus_].card;
            if (card.top - scroll_target_ < kTitle) scroll_to(card.top - kTitle);
            else if (card.bottom - scroll_target_ > height_) scroll_to(card.bottom - height_ + kPad);
        }
    } else if (focus_ >= 0 && focus_ < static_cast<int>(items_.size())) {
        const Item item = items_[focus_];
        if (item.kind == Item::Kind::slider) {
            const int step = key == VK_LEFT ? -1 : key == VK_RIGHT ? 1 : key == VK_PRIOR ? 10 : key == VK_NEXT ? -10 : 0;
            if (step && item.changed) {
                item.changed(std::clamp(item.level + step, 0, 100));
                if (item.released) item.released();
                refresh();
            }
        } else if ((item.kind == Item::Kind::choice || item.kind == Item::Kind::segments) && (key == VK_LEFT || key == VK_RIGHT)) {
            const int count = static_cast<int>(item.options.size());
            if (count && item.selected >= 0 && item.changed) item.changed((item.selected + (key == VK_RIGHT ? 1 : count - 1)) % count), refresh();
        } else if (item.kind == Item::Kind::key && key == VK_DELETE && item.clicked) {
            item.clicked(), refresh();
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
        canvas_.paint(window_, dpi_, width_, rtl_, [this] { draw(); });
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
        if (wparam == kScrollTimer) {
            step_bar();
            SetTimer(window_, kScrollTimer, kRepeatMs, nullptr);
        } else if (wparam == kColourTimer) {
            tell_colour();
            return 0;
        } else if (wparam == kCaretTimer) {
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
        pointer_ = at;
        if (asking_) {
            if (const int button = question_button_at(at); button != question_hover_) {
                question_hover_ = button;
                InvalidateRect(window_, nullptr, FALSE);
            }
            return 0;
        }
        if (const auto row = item_at(at); row && items_[*row].kind == Item::Kind::key) InvalidateRect(window_, nullptr, FALSE);
        if (!tracking_) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
            tracking_ = TrackMouseEvent(&track) != FALSE;
        }
        if (bar_held_ != Bar::none) {
            drag_bar(at.y);
            return 0;
        }
        if (!carried_.empty()) {
            carry(at.y + page_scroll());
            return 0;
        }
        if (!dragging_.empty()) {
            if (const auto index = find(dragging_); index && items_[*index].kind == Item::Kind::colour) set_colour(*index, {at.x, at.y + page_scroll()});
            else if (index) set_slider(*index, at.x);
            return 0;
        }
        if (const Bar over = bar_at(at); over != bar_hover_) {
            bar_hover_ = over;
            InvalidateRect(window_, nullptr, FALSE);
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
        if (const auto open = popup()) {
            if (picker_open()) {
                int column = 0;
                const int row = picker_row(*open, at, column);
                if (const int now = row >= 0 ? column * 100 + row : -1; now != picker_hover_) {
                    picker_hover_ = now;
                    InvalidateRect(window_, nullptr, FALSE);
                }
                return 0;
            }
            return 0;
        }
        const auto index = item_at(at);
        if (index && (items_[*index].grid || items_[*index].id == expanded_)) {
            const int tile = tile_at(*index, {at.x, at.y + page_scroll()});
            if (tile != list_hover_) {
                list_hover_ = tile;
                InvalidateRect(window_, nullptr, FALSE);
            }
        }
        const int arrow = index ? segment_arrow(*index, {at.x, at.y + page_scroll()}) : 0;
        if (std::exchange(arrow_hover_, arrow) != arrow) InvalidateRect(window_, nullptr, FALSE);
        const std::wstring now_hovered = index && reacts(*index, {at.x, at.y + page_scroll()}) ? items_[*index].id : L"";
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
        bar_hover_ = Bar::none;
        arrow_hover_ = 0;
        if (!hovered_.empty()) hovers_[hovered_].aim(0, GetTickCount64(), ms(kFast));
        hovered_.clear();
        hovered_page_ = -1;
        animate();
        return 0;
    case WM_LBUTTONUP:
        if (!dragging_.empty() || !carried_.empty() || selecting_ || bar_held_ != Bar::none) ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        release_bar();
        if (!carried_.empty()) {
            carried_.clear();
            layout();  // it settles where it belongs
            animate();
        }
        if (!dragging_.empty()) {
            tell_colour();
            const auto index = find(dragging_);
            const auto released = index ? items_[*index].released : nullptr;
            dragging_.clear();
            if (released) released();
            refresh();
        }
        selecting_ = false;
        return 0;
    case WM_MOUSEWHEEL:
        if (asking_) return 0;
        if (picker_open()) {
            POINT at{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            ScreenToClient(window_, &at);
            const std::size_t index = *find(expanded_);
            int column = picker_columns() - 1;
            while (column > 0 && point(MAKELPARAM(at.x, at.y)).x < column_rect(index, column).left) --column;
            scroll_column(column, column_scroll_[column] - GET_WHEEL_DELTA_WPARAM(wparam) * kOption * 2 / WHEEL_DELTA);
            return 0;
        }
        scroll_to(scroll_target_ - GET_WHEEL_DELTA_WPARAM(wparam) * 60.0f / WHEEL_DELTA);
        return 0;
    case WM_KEYDOWN:
        key_down(static_cast<int>(wparam));
        return 0;
    case WM_SYSKEYDOWN:
        if (!capturing_.empty()) {
            captured_key(static_cast<unsigned>(wparam), held_modifiers());
            return 0;
        }
        break;
    case WM_CHAR:
        if (!focused_field_.empty() && wparam >= 0x20 && wparam != 0x7F) type(std::wstring(1, static_cast<wchar_t>(wparam)));
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wparam) == WA_INACTIVE) stop_capture();
        else if (model_.in_front) model_.in_front(window_);
        if (LOWORD(wparam) != WA_INACTIVE && !items_.empty()) refresh();  // Windows may have been changed meanwhile
        break;
    case WM_EXITSIZEMOVE:
        if (model_.in_front) model_.in_front(window_);
        break;
    case WM_SIZE:
        if (wparam == SIZE_MINIMIZED) break;
        close_list();
        tops_.clear();
        depths_.clear();
        layout();
        if (wparam == SIZE_RESTORED) wanted_width_ = width_, wanted_height_ = height_;
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    case WM_GETMINMAXINFO: {
        RECT least{0, 0, MulDiv(static_cast<int>(kMinWidth), dpi_, 96), MulDiv(static_cast<int>(kMinHeight), dpi_, 96)};
        AdjustWindowRectExForDpi(&least, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi_);
        reinterpret_cast<MINMAXINFO*>(lparam)->ptMinTrackSize = {least.right - least.left, least.bottom - least.top};
        return 0;
    }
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
    case WM_GETOBJECT:
        if (const auto answered = access_.answer(window_, wparam, lparam, text_.title,
                {[this] { return access_nodes(); }, [this](const std::wstring& id) { access_invoke(id); },
                 [this](const std::wstring& id, int value) { access_set(id, value); },
                 [this](const std::wstring& id, const std::wstring& value) { access_text(id, value); }})) {
            return *answered;
        }
        break;
    case WM_DESTROY:
        access_.detach();
        window_ = nullptr;
        canvas_.release();
        edits_.clear();
        switches_.clear();
        hovers_.clear();
        appear_.clear();
        tops_.clear();
        depths_.clear();
        items_.clear();
        placed_.clear();
        focused_field_.clear();
        expanded_.clear();
        capturing_.clear();
        if (model_.closed) model_.closed();
        hint_id_.clear();
        bar_held_ = bar_hover_ = Bar::none;
        dragging_.clear();
        hovered_.clear();
        focus_ = hovered_page_ = -1;
        offered_.clear();
        closing_.clear();
        asking_ = false;
        question_ = {};
        question_in_.set(0);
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
