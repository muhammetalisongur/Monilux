#include <doctest.h>

#include <atomic>
#include <future>
#include <vector>

#include "core/worker.h"

using monilux::Worker;

TEST_CASE("only the newest job of a key runs, keys keep their order") {
    std::promise<void> release;
    auto released = release.get_future();
    std::promise<void> started;
    std::vector<int> ran;
    {
        Worker worker;
        worker.post("block", [&] { started.set_value(); released.wait(); });
        started.get_future().wait();
        for (int i = 1; i <= 100; ++i) worker.post("a", [&ran, i] { ran.push_back(i); });
        worker.post("b", [&ran] { ran.push_back(-1); });
        worker.post("a", [&ran] { ran.push_back(101); });
        release.set_value();
    }
    CHECK(ran == std::vector<int>{101, -1});
}

TEST_CASE("queued jobs finish before the worker is destroyed") {
    std::atomic<int> count{0};
    {
        Worker worker;
        worker.post("x", [&] { ++count; });
        worker.post("y", [&] { ++count; });
    }
    CHECK(count == 2);
}
