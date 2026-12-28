#include <doctest.h>

#include "core/text_edit.h"

using namespace monilux;

TEST_CASE("a number field drops letters when typed or pasted") {
    TextEdit field(FieldKind::number);
    CHECK_FALSE(field.insert(L"a"));
    CHECK(field.text().empty());
    CHECK_FALSE(field.insert(L"ab-12.5x.7"));
    CHECK(field.text() == L"-12.57");
}

TEST_CASE("number fields accept a comma as separator and only one minus at the start") {
    TextEdit field(FieldKind::number);
    CHECK(field.insert(L"38,5"));
    CHECK(field.text() == L"38.5");
    field.home(false);
    CHECK(field.insert(L"-"));
    CHECK_FALSE(field.insert(L"-"));
    CHECK(field.text() == L"-38.5");
}

TEST_CASE("editing with caret and selection") {
    TextEdit field;
    field.set(L"antalya");
    field.left(false);
    field.backspace();
    CHECK(field.text() == L"antala");
    field.home(false);
    field.right(true);
    field.right(true);
    CHECK(field.selected() == L"an");
    field.insert(L"An");
    CHECK(field.text() == L"Antala");
    field.select_all();
    field.erase();
    CHECK(field.text().empty());
    field.backspace();
    field.left(false);
    CHECK(field.caret() == 0);
}

TEST_CASE("control characters are removed and surrogate pairs stay whole") {
    TextEdit field;
    CHECK_FALSE(field.insert(L"a\r\nb\t"));
    CHECK(field.text() == L"ab");
    field.set(L"\xD83C\xDF0D");
    field.backspace();
    CHECK(field.text().empty());
}

TEST_CASE("a time field takes digits and one separator") {
    TextEdit field(FieldKind::time);
    CHECK_FALSE(field.insert(L"a-0:7:30x"));
    CHECK(field.text() == L"0:730");
    field.set(L"19.05");
    CHECK(field.text() == L"19.05");
    CHECK_FALSE(field.insert(L"1"));  // five characters at most
}

TEST_CASE("a digits field takes digits only, a hex field one byte") {
    TextEdit digits(FieldKind::digits);
    CHECK_FALSE(digits.insert(L"-1a2.5"));
    CHECK(digits.text() == L"125");
    TextEdit hex(FieldKind::hex);
    CHECK_FALSE(hex.insert(L"xdg6-1"));
    CHECK(hex.text() == L"D6");
}

TEST_CASE("a colour field takes six digits, also with a sign before them") {
    TextEdit colour(FieldKind::colour);
    CHECK(colour.insert(L"#0078d4"));
    CHECK(colour.text() == L"0078D4");
    CHECK_FALSE(colour.insert(L"1"));
    colour.set(L"");
    CHECK_FALSE(colour.insert(L"zx12"));
    CHECK(colour.text() == L"12");
}
