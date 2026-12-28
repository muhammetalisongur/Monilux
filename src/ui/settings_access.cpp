// The settings window as UI Automation elements: the menu, every row, and an open list.
#include "platform/system.h"
#include "ui/settings_window.h"

#include <algorithm>
#include <cmath>

#include "core/clock_schedule.h"

namespace monilux {
namespace {

constexpr wchar_t kPage[] = L"page:", kEntry[] = L"entry:", kOption[] = L"option:", kClear[] = L"clear:";

// Row and option of "option:3:row-id" or "entry:3:row-id".
std::pair<int, std::wstring> split(const std::wstring& id) {
    const std::size_t from = id.find(L':') + 1, colon = id.find(L':', from);
    return {static_cast<int>(std::wcstol(id.c_str() + from, nullptr, 10)), id.substr(colon + 1)};
}

}  // namespace

std::vector<AccessNode> SettingsWindow::access_nodes() const {
    std::vector<AccessNode> nodes;
    if (!window_) return nodes;
    if (asking_) return question_nodes();  // nothing else can be reached meanwhile
    const float scale = dpi_ / 96.0f, scroll = page_scroll();
    // Layout coordinates are unmirrored; a mirrored window is drawn the other way round.
    const auto pixels = [&](D2D1_RECT_F r, float lift) {
        const float left = rtl_ ? width_ - r.right : r.left, right = rtl_ ? width_ - r.left : r.right;
        return RECT{std::lround(left * scale), std::lround((r.top - lift) * scale), std::lround(right * scale),
                    std::lround((r.bottom - lift) * scale)};
    };
    for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
        AccessNode node{kPage + std::to_wstring(i), pages_[i].name, UIA_TabItemControlTypeId, pixels(page_rect(i), 0)};
        if (!pages_[i].badge.empty()) node.name += L", " + pages_[i].badge;
        node.selected = i == page_;
        node.invokable = true;
        nodes.push_back(std::move(node));
    }
    for (std::size_t i = 0; i < items_.size() && i < placed_.size(); ++i) {
        const Item& item = items_[i];
        const Placed& placed = placed_[i];
        std::wstring name = item.label;
        if (!item.detail.empty()) name += (name.empty() ? L"" : name.back() == L'?' ? L" " : L". ") + item.detail;
        // A row without its own words takes those of its card, or of the heading above.
        for (std::size_t above = i; name.empty() && above > 0; --above) {
            if (item.joined && items_[above - 1].joined) continue;
            name = items_[above - 1].label;
        }
        AccessNode node{item.id, name, UIA_TextControlTypeId, pixels(placed.card, scroll)};
        node.focused = focus_ == static_cast<int>(i) || focused_field_ == item.id;
        switch (item.kind) {
        case Item::Kind::heading:
        case Item::Kind::note:
            node.type = UIA_TextControlTypeId;
            break;
        case Item::Kind::toggle:
            node.type = UIA_CheckBoxControlTypeId;
            node.toggled = item.on;
            break;
        case Item::Kind::choice:
            node.type = UIA_ComboBoxControlTypeId;
            node.invokable = true;
            node.value = item.selected >= 0 && item.selected < static_cast<int>(item.options.size()) ? item.options[item.selected] : item.value;
            break;
        case Item::Kind::segments: {
            const float width = (placed.control.right - placed.control.left) / std::max<std::size_t>(item.options.size(), 1);
            for (std::size_t o = 0; o < item.options.size(); ++o) {
                const float left = placed.control.left + o * width;
                // Symbols have no words: they are told apart by their number.
                const std::wstring words = item.glyphs ? name + L" " + std::to_wstring(o + 1) : name + L": " + item.options[o];
                AccessNode option{kOption + std::to_wstring(o) + L":" + item.id, words, UIA_RadioButtonControlTypeId,
                                  pixels(D2D1::RectF(left, placed.control.top, left + width, placed.control.bottom), scroll)};
                option.selected = static_cast<int>(o) == item.selected;
                option.invokable = true;
                nodes.push_back(std::move(option));
            }
            continue;
        }
        case Item::Kind::place:
            node.type = UIA_ListItemControlTypeId;
            node.name = std::to_wstring(item.selected + 1) + L". " + name;
            break;
        case Item::Kind::slider:
            node.type = UIA_SliderControlTypeId;
            node.range = item.level;
            break;
        case Item::Kind::time:
            node.type = UIA_ComboBoxControlTypeId;
            node.invokable = true;
            node.value = item.value;
            break;
        case Item::Kind::action:
        case Item::Kind::key:
            node.type = UIA_ButtonControlTypeId;
            node.invokable = true;
            if (item.fold) node.toggled = item.fold == 2;
            if (!item.button.empty()) node.name = name + L": " + item.button;
            if (!item.value.empty()) node.name += L" (" + item.value + L")";
            break;
        case Item::Kind::field: {
            node.type = UIA_EditControlTypeId;
            const auto edit = edits_.find(item.id);
            node.value = edit != edits_.end() ? edit->second.text() : item.value;
            node.invokable = !item.button.empty();
            break;
        }
        }
        if (item.kind == Item::Kind::key && item.clicked) {
            AccessNode clear{kClear + item.id, item.label + L": " + text_.remove, UIA_ButtonControlTypeId,
                             pixels(D2D1::RectF(placed.control.right - 30, placed.control.top, placed.control.right, placed.control.bottom), scroll)};
            clear.invokable = true;
            nodes.push_back(std::move(clear));
        }
        nodes.push_back(std::move(node));
    }
    if (const auto index = find(expanded_); index && items_[*index].kind == Item::Kind::choice && placed_[*index].columns) {
        const Item& item = items_[*index];
        for (int o = 0; o < static_cast<int>(item.options.size()); ++o) {
            AccessNode entry{kEntry + std::to_wstring(o) + L":" + expanded_, item.options[o], UIA_ListItemControlTypeId,
                             pixels(tile_rect(*index, o), scroll)};
            entry.invokable = true;
            entry.selected = o == item.selected;
            nodes.push_back(std::move(entry));
        }
    } else if (index) {
        const D2D1_RECT_F list = list_rect(*index);
        const auto& options = items_[*index].options;
        for (std::size_t o = 0; o < options.size(); ++o) {
            const float top = list.top + o * 36.0f - list_scroll_;
            if (top + 36 < list.top || top > list.bottom) continue;
            AccessNode entry{kEntry + std::to_wstring(o) + L":" + expanded_, options[o], UIA_ListItemControlTypeId,
                             pixels(D2D1::RectF(list.left, top, list.right, top + 36), scroll)};
            entry.invokable = true;
            entry.selected = static_cast<int>(o) == items_[*index].selected;
            nodes.push_back(std::move(entry));
        }
    }
    return nodes;
}

void SettingsWindow::access_invoke(const std::wstring& id) {
    if (asking_) {
        if (id == L"question.confirm" || id == L"question.cancel") answer(id == L"question.confirm");
        return;
    }
    if (id.starts_with(kPage)) {
        select_page(static_cast<int>(std::wcstol(id.c_str() + std::size(kPage) - 1, nullptr, 10)));
    } else if (id.starts_with(kOption)) {
        const auto [option, row] = split(id);
        const auto index = find(row);
        if (!index || !items_[*index].changed || option == items_[*index].selected) return;
        const auto changed = items_[*index].changed;  // the callback rebuilds the rows
        changed(option);
        refresh();
    } else if (id.starts_with(kClear)) {
        const auto index = find(id.substr(std::size(kClear) - 1));
        if (!index || !items_[*index].clicked) return;
        const auto remove = items_[*index].clicked;
        remove();
        refresh();
    } else if (id.starts_with(kEntry)) {
        const auto [option, row] = split(id);
        if (const auto index = find(row)) choose(*index, option);
    } else if (const auto index = find(id)) {
        if (items_[*index].kind == Item::Kind::field) {
            submit(id);
        } else {
            activate(*index, {placed_[*index].card.left, placed_[*index].card.top});
            if (window_) refresh();
        }
    }
}

void SettingsWindow::access_set(const std::wstring& id, int value) {
    const auto index = find(id);
    if (!index || items_[*index].kind != Item::Kind::slider) return;
    const D2D1_RECT_F control = placed_[*index].control;
    set_slider(*index, control.left + value * (control.right - control.left) / 100);
    refresh();  // a summary above may name the value
}

void SettingsWindow::access_text(const std::wstring& id, const std::wstring& value) {
    const auto index = find(id);
    if (index && items_[*index].kind == Item::Kind::time && items_[*index].changed) {
        const auto changed = items_[*index].changed;
        std::string digits;
        for (const wchar_t c : value) digits += c < 128 ? static_cast<char>(c) : '?';
        auto minute = parse_time(digits);
        // Also the way it is shown, "7:30 PM" for example, in any language.
        for (int i = 0; i < 24 * 60 && !minute; ++i) {
            if (clock_text(i) == value) minute = i;
        }
        if (minute) changed(*minute);
        refresh();
        return;
    }
    if (!index || items_[*index].kind != Item::Kind::field || !items_[*index].submitted) return;
    const auto submitted = items_[*index].submitted;
    TextEdit typed(items_[*index].field_kind);
    typed.set(value);  // drops what could not be typed either
    edits_.erase(id);
    submitted(typed.text());
    if (window_) refresh();
}

}  // namespace monilux
