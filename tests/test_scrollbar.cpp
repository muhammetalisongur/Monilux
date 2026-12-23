#include <doctest.h>

#include "core/scrollbar.h"

using namespace monilux;

TEST_CASE("the thumb shows where the page is") {
    CHECK(scroll_thumb(80, 500, 600, 1200, 0).top == 80);
    CHECK(scroll_thumb(80, 500, 600, 1200, 0).length == 250);
    CHECK(scroll_thumb(80, 500, 600, 1200, 600).top == 330);
    CHECK(scroll_thumb(80, 500, 600, 1200, 9999).top == 330);
}

TEST_CASE("a very long page keeps a thumb that can be grabbed") {
    CHECK(scroll_thumb(0, 500, 600, 100000, 0).length == kShortestThumb);
}

TEST_CASE("dragging the thumb is the reverse of showing it") {
    const float top = scroll_thumb(80, 500, 600, 1500, 321).top;
    CHECK(scroll_for_thumb(top, 80, 500, 600, 1500) == doctest::Approx(321));
    CHECK(scroll_for_thumb(-50, 80, 500, 600, 1500) == 0);
    CHECK(scroll_for_thumb(5000, 80, 500, 600, 1500) == 900);
}

TEST_CASE("nothing to scroll") {
    CHECK(scroll_for_thumb(200, 80, 500, 600, 400) == 0);
    CHECK(scroll_thumb(80, 500, 600, 400, 0).length == 500);
}
