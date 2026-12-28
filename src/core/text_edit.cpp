#include "core/text_edit.h"

#include <algorithm>

namespace monilux {
namespace {

bool is_low_surrogate(wchar_t c) { return c >= 0xDC00 && c <= 0xDFFF; }

}  // namespace

void TextEdit::set(std::wstring_view text) {
    text_.clear();
    caret_ = anchor_ = 0;
    insert(text);
}

bool TextEdit::delete_selection() {
    if (caret_ == anchor_) return false;
    const auto from = std::min(caret_, anchor_);
    text_.erase(from, std::max(caret_, anchor_) - from);
    caret_ = anchor_ = from;
    return true;
}

bool TextEdit::insert(std::wstring_view input) {
    delete_selection();
    bool all = true;
    for (wchar_t c : input) {
        bool accept = c >= 0x20 && c != 0x7F && text_.size() < kMaxLength;
        if (kind_ == FieldKind::number) {
            if (c == L',') c = L'.';
            const bool before_minus = caret_ == 0 && !text_.empty() && text_.front() == L'-';
            accept = accept && !before_minus &&
                     ((c >= L'0' && c <= L'9') || (c == L'-' && caret_ == 0) || (c == L'.' && text_.find(L'.') == std::wstring::npos));
        }
        if (kind_ == FieldKind::digits) accept = accept && c >= L'0' && c <= L'9';
        if (kind_ == FieldKind::colour && c == L'#') continue;
        if (kind_ == FieldKind::hex || kind_ == FieldKind::colour) {
            if (c >= L'a' && c <= L'f') c = static_cast<wchar_t>(c - L'a' + L'A');
            accept = accept && text_.size() < (kind_ == FieldKind::hex ? 2u : 6u) && ((c >= L'0' && c <= L'9') || (c >= L'A' && c <= L'F'));
        }
        if (kind_ == FieldKind::time) {
            const bool separator = (c == L':' || c == L'.') && text_.find_first_of(L":.") == std::wstring::npos;
            accept = accept && text_.size() < 5 && ((c >= L'0' && c <= L'9') || separator);
        }
        if (!accept) {
            all = false;
            continue;
        }
        text_.insert(text_.begin() + static_cast<std::ptrdiff_t>(caret_), c);
        anchor_ = ++caret_;
    }
    return all;
}

void TextEdit::backspace() {
    if (delete_selection() || caret_ == 0) return;
    left(true);
    delete_selection();
}

void TextEdit::erase() {
    if (delete_selection() || caret_ == text_.size()) return;
    right(true);
    delete_selection();
}

void TextEdit::place(std::size_t position, bool select) {
    caret_ = std::min(position, text_.size());
    if (caret_ < text_.size() && is_low_surrogate(text_[caret_])) ++caret_;
    if (!select) anchor_ = caret_;
}

void TextEdit::left(bool select) {
    if (caret_ > 0) {
        --caret_;
        if (caret_ > 0 && is_low_surrogate(text_[caret_])) --caret_;
    }
    if (!select) anchor_ = caret_;
}

void TextEdit::right(bool select) { place(caret_ + 1, select); }
void TextEdit::home(bool select) { place(0, select); }
void TextEdit::end(bool select) { place(text_.size(), select); }

void TextEdit::select_all() {
    anchor_ = 0;
    caret_ = text_.size();
}

std::wstring TextEdit::selected() const {
    const auto from = std::min(caret_, anchor_);
    return text_.substr(from, std::max(caret_, anchor_) - from);
}

}  // namespace monilux
