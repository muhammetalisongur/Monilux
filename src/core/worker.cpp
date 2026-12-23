#include "core/worker.h"

#include <utility>

namespace monilux {

Worker::Worker() : thread_([this] { run(); }) {}

Worker::~Worker() {
    {
        const std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

void Worker::post(const std::string& key, std::function<void()> job) {
    {
        const std::lock_guard lock(mutex_);
        if (const auto [it, added] = jobs_.insert_or_assign(key, std::move(job)); added) order_.push_back(key);
    }
    wake_.notify_one();
}

void Worker::run() {
    std::unique_lock lock(mutex_);
    for (;;) {
        wake_.wait(lock, [this] { return stopping_ || !order_.empty(); });
        if (order_.empty()) return;
        const auto node = jobs_.extract(order_.front());
        order_.pop_front();
        lock.unlock();
        node.mapped()();
        lock.lock();
    }
}

}  // namespace monilux
