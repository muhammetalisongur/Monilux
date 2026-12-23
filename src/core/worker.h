#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace monilux {

// One background thread. A job posted under a key replaces a job with the same key
// that has not started yet, so a dragged slider cannot build a queue.
class Worker {
public:
    Worker();
    ~Worker();  // runs what is queued, then joins
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    void post(const std::string& key, std::function<void()> job);

private:
    void run();

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::string> order_;
    std::map<std::string, std::function<void()>> jobs_;
    bool stopping_ = false;
    std::thread thread_;
};

}  // namespace monilux
