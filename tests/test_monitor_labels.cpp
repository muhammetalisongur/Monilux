#include <doctest.h>

#include "core/monitor_labels.h"

using monilux::monitor_labels;

TEST_CASE("unique names stay as they are") {
    CHECK(monitor_labels({L"A", L"B"}, {0, 100}) == std::vector<std::wstring>{L"A", L"B"});
}

TEST_CASE("equal names are numbered from left to right") {
    CHECK(monitor_labels({L"A", L"B", L"A"}, {1920, 0, -1920})
          == std::vector<std::wstring>{L"A (2)", L"B", L"A (1)"});
}
