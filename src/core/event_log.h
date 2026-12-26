#pragma once

#include <atomic>
#include <cstddef>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>

#include "core/settings.h"

namespace monilux {

// What happened lately, for finding out why something does not work. Off it costs one flag;
// on it keeps the newest lines in memory, never in a file by itself. Any thread.
class EventLog {
public:
    static constexpr std::size_t kMostLines = 1000;

    void record(bool on);  // off forgets what was there
    bool on() const { return on_.load(std::memory_order_relaxed); }
    void add(std::string_view time, std::string_view line);
    std::string text() const;

private:
    std::atomic<bool> on_ = false;
    mutable std::mutex mutex_;
    std::deque<std::string> lines_;
};

EventLog& event_log();
void log_event(std::string_view line);  // with the time of now; nothing while it is off

// Monitor ids inside a text as "MODEL/UID1": enough to tell them apart.
std::string short_monitor_ids(std::string_view text);
// The settings without what is personal: places, names, programs and paths.
std::string shareable_settings(const Settings& settings);

}  // namespace monilux
