#include <doctest.h>

#include "core/percent.h"

using namespace monilux;

TEST_CASE("the percent sign stands where the language puts it") {
    CHECK((percent_text(30) == L"30%"));
    set_percent_sign_first(true);
    CHECK((percent_text(30) == L"%30"));
    CHECK((percent_text(0) == L"%0"));
    set_percent_sign_first(false);
}
