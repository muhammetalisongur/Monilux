#include <doctest.h>

#include "core/refresh_gate.h"

using monilux::RefreshGate;

TEST_CASE("only one reading is in flight") {
    RefreshGate gate;
    CHECK(gate.request());
    CHECK_FALSE(gate.request());
    CHECK(gate.accept());
    CHECK(gate.request());
}

TEST_CASE("a change after the request makes the reading stale") {
    RefreshGate gate;
    REQUIRE(gate.request());
    gate.changed();
    CHECK_FALSE(gate.accept());
    CHECK(gate.request());  // read again
    CHECK(gate.accept());
}

TEST_CASE("a change with nothing in flight does not matter") {
    RefreshGate gate;
    gate.changed();
    REQUIRE(gate.request());
    CHECK(gate.accept());
}
