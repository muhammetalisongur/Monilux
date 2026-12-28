#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace monilux {

// number: digits, one leading minus, one separator. digits: only those. time: up to "23:59".
// hex: a byte, two characters. colour: six of them, a # before them is dropped.
enum class FieldKind { text, number, digits, time, hex, colour };

// Content, caret and selection of a single line field. Typing and pasting both go through
// insert(), so a number field can never hold letters.
class TextEdit {
public:
    explicit TextEdit(FieldKind kind = FieldKind::text) : kind_(kind) {}

    void set(std::wstring_view text);  // caret to the end
    bool insert(std::wstring_view text);  // false when something was dropped
    void backspace();
    void erase();                          // the Delete key
    void left(bool select);
    void right(bool select);
    void home(bool select);
    void end(bool select);
    void place(std::size_t position, bool select);
    void select_all();

    const std::wstring& text() const { return text_; }
    std::wstring selected() const;
    std::size_t caret() const { return caret_; }
    std::size_t anchor() const { return anchor_; }

private:
    bool delete_selection();

    static constexpr std::size_t kMaxLength = 200;
    FieldKind kind_;
    std::wstring text_;
    std::size_t caret_ = 0, anchor_ = 0;
};

}  // namespace monilux
