// The question over the settings window: a card in the middle, everything else out of reach.
#include "ui/settings_window.h"

#include <algorithm>
#include <cmath>

namespace monilux {
namespace {

constexpr float kWide = 470, kPad = 24, kLine = 34, kButton = 36, kGap = 8;
constexpr std::uint32_t kInMs = 220, kOutMs = 120;

}  // namespace

void SettingsWindow::ask(Question question) {
    if (!window_) return;
    leave_field();
    stop_capture();
    close_list();
    question_ = std::move(question);
    asking_ = true;
    question_focus_ = 0;  // a stray Enter changes nothing
    question_hover_ = -1;
    question_in_.set(0);
    question_in_.aim(1, GetTickCount64(), ms(kInMs));
    animate();
}

void SettingsWindow::answer(bool yes) {
    if (!asking_) return;
    asking_ = false;
    question_in_.aim(0, GetTickCount64(), ms(kOutMs));
    const auto confirmed = question_.confirmed;
    if (yes && confirmed) confirmed();
    refresh();
}

SettingsWindow::QuestionShape SettingsWindow::question_shape() const {
    QuestionShape shape;
    const float width = std::min(kWide, width_ - 2 * kPad), inner = width - 2 * kPad;
    const auto height_of = [&](const std::wstring& text, Canvas::Font font) {
        return text.empty() ? 0.0f : canvas_.text_height(text, inner, font) + 4;
    };
    const float title = height_of(question_.title, Canvas::Font::title), text = height_of(question_.text, Canvas::Font::text);
    const float lines = question_.lines.empty() ? 0.0f : question_.lines.size() * kLine + 12;
    const float note = height_of(question_.note, Canvas::Font::caption);
    const float gaps = (lines > 0 ? 12.0f : 0.0f) + (note > 0 ? 12.0f : 0.0f) + 20;
    const float height = kPad + title + text + lines + note + gaps + kButton + kPad;
    const float left = (width_ - width) / 2, top = std::max(8.0f, (height_ - height) / 2);
    shape.card = D2D1::RectF(left, top, left + width, top + height);
    float y = top + kPad;
    const auto take = [&](float tall, float before) {
        if (tall <= 0) return D2D1::RectF(0, 0, 0, 0);
        y += before;
        const auto area = D2D1::RectF(left + kPad, y, left + width - kPad, y + tall);
        y += tall;
        return area;
    };
    shape.title = take(title, 0);
    shape.text = take(text, 0);
    shape.lines = take(lines, 12);
    shape.note = take(note, 12);
    const auto buttons = take(kButton, 20);
    const float half = (inner - kGap) / 2;
    shape.buttons[1] = D2D1::RectF(buttons.left, buttons.top, buttons.left + half, buttons.bottom);  // as in Windows: yes first
    shape.buttons[0] = D2D1::RectF(buttons.right - half, buttons.top, buttons.right, buttons.bottom);
    return shape;
}

int SettingsWindow::question_button_at(D2D1_POINT_2F at) const {
    const QuestionShape shape = question_shape();
    for (int i = 0; i < 2; ++i) {
        const auto& r = shape.buttons[i];
        if (at.x >= r.left && at.x < r.right && at.y >= r.top && at.y < r.bottom) return i;
    }
    return -1;
}

void SettingsWindow::question_key(int key) {
    if (key == VK_ESCAPE) return answer(false);
    if (key == VK_RETURN || key == VK_SPACE) return answer(question_focus_ == 1);
    if (key == VK_TAB || key == VK_LEFT || key == VK_RIGHT) {
        question_focus_ = 1 - question_focus_;
        InvalidateRect(window_, nullptr, FALSE);
    }
}

void SettingsWindow::draw_question(std::uint64_t now) {
    const float in = question_in_.at(now);
    if (in <= 0) return;
    const Palette colors = palette(light_, false);  // opaque: it lies over the page
    canvas_.fade(in);
    canvas_.fill(D2D1::RectF(0, 0, width_, height_), 0, D2D1::ColorF(0x000000, light_ ? 0.3f : 0.5f));
    const QuestionShape shape = question_shape();
    const float rise = (1 - in) * 16;
    const auto moved = [rise](D2D1_RECT_F r) {
        r.top += rise;
        r.bottom += rise;
        return r;
    };
    const auto card = moved(shape.card);
    canvas_.fill(card, 10, light_ ? D2D1::ColorF(0xFFFFFF) : D2D1::ColorF(0x2B2B31));
    canvas_.outline(card, 10, colors.track, 1);
    canvas_.text(question_.title, moved(shape.title), Canvas::Font::title, colors.text, Canvas::Align::leading, true);
    canvas_.text(question_.text, moved(shape.text), Canvas::Font::text, colors.secondary, Canvas::Align::leading, true);

    if (!question_.lines.empty()) {
        const auto box = moved(shape.lines);
        canvas_.fill(box, 8, colors.hover);
        const float width = box.right - box.left, middle = box.left + width * 0.60f;
        float labels = 0;  // what they leave is for the values
        for (const Question::Line& line : question_.lines) labels = std::max(labels, canvas_.text_width(line.label, Canvas::Font::text));
        const float values = box.left + 14 + std::min(labels + 1, width * 0.36f - 14);
        for (std::size_t i = 0; i < question_.lines.size(); ++i) {
            const Question::Line& line = question_.lines[i];
            const float top = box.top + 6 + i * kLine, bottom = top + kLine;
            canvas_.text(line.label, D2D1::RectF(box.left + 14, top, values, bottom), Canvas::Font::text, colors.text);
            canvas_.text(line.before, D2D1::RectF(values + 8, top, middle - 14, bottom), Canvas::Font::text, colors.secondary,
                         Canvas::Align::trailing);
            const float y = (top + bottom) / 2;  // an arrow from what is to what will be
            canvas_.line({middle - 6, y}, {middle + 7, y}, colors.secondary, 1.4f);
            canvas_.line({middle + 3, y - 4}, {middle + 7, y}, colors.secondary, 1.4f);
            canvas_.line({middle + 3, y + 4}, {middle + 7, y}, colors.secondary, 1.4f);
            canvas_.text(line.after, D2D1::RectF(middle + 18, top, box.right - 8, bottom), Canvas::Font::strong, colors.text);
        }
    }
    canvas_.text(question_.note, moved(shape.note), Canvas::Font::caption, colors.secondary, Canvas::Align::leading, true);

    for (int i = 0; i < 2; ++i) {
        const auto r = moved(shape.buttons[i]);
        auto back = i == 1 ? colors.high : colors.hover;
        if (question_hover_ == i) back = i == 1 ? colors.sun : D2D1::ColorF(back.r, back.g, back.b, back.a * 2);
        canvas_.fill(r, 6, back);
        canvas_.text(i == 1 ? question_.confirm : text_.cancel, r, Canvas::Font::strong, i == 1 ? D2D1::ColorF(0x1B1B1F) : colors.text,
                     Canvas::Align::center);
        if (question_focus_ == i) canvas_.outline(D2D1::RectF(r.left - 2, r.top - 2, r.right + 2, r.bottom + 2), 8, colors.text, 1.5f);
    }
    canvas_.fade(1);
}

std::vector<AccessNode> SettingsWindow::question_nodes() const {
    const QuestionShape shape = question_shape();
    const float scale = dpi_ / 96.0f;
    const auto pixels = [&](const D2D1_RECT_F& r) {
        const float left = rtl_ ? width_ - r.right : r.left, right = rtl_ ? width_ - r.left : r.right;
        return RECT{std::lround(left * scale), std::lround(r.top * scale), std::lround(right * scale), std::lround(r.bottom * scale)};
    };
    std::wstring words = question_.title + L". " + question_.text;
    for (const Question::Line& line : question_.lines) words += L". " + line.label + L": " + line.before + L", " + line.after;
    if (!question_.note.empty()) words += L". " + question_.note;
    std::vector<AccessNode> nodes{{L"question", words, UIA_TextControlTypeId, pixels(shape.card)}};
    for (int i = 1; i >= 0; --i) {
        AccessNode button{i ? L"question.confirm" : L"question.cancel", i ? question_.confirm : text_.cancel, UIA_ButtonControlTypeId,
                          pixels(shape.buttons[i])};
        button.invokable = true;
        button.focused = question_focus_ == i;
        nodes.push_back(std::move(button));
    }
    return nodes;
}

}  // namespace monilux
