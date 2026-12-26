#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace monilux {

// The user's own times of day, as minutes after midnight, sorted and unique.
std::optional<int> parse_time(std::string_view text);  // "7", "07:30", "19.05"
std::string format_time(int minute);                   // "07:30"
// Whether a Windows time format such as "h:mm tt" counts the hours to 12.
bool twelve_hours(std::wstring_view time_format);
// The columns a time is picked from: 0 the hour, 1 the minute and, with 12 hours, 2 the half of
// the day. The rows of the hours begin with midnight or noon, which 12 hours call 12.
int time_rows(int column, bool twelve);
int time_row(int minute, int column, bool twelve);
int with_time_row(int minute, int column, int row, bool twelve);
std::vector<int> parse_times(std::string_view list);   // "07:00,19:30"; bad entries are dropped
std::string format_times(const std::vector<int>& times);
void add_time(std::vector<int>& times, int minute);

struct ClockState {
    int minute = 0;                  // start of the slot in force
    std::int64_t since_seconds = 0;  // seconds since it started (it may be yesterday's last one)
    std::int64_t wait_seconds = 0;   // until the next one starts
};
// `second_of_day` is local time. Empty when there are no times.
std::optional<ClockState> clock_state(const std::vector<int>& times, int second_of_day);

}  // namespace monilux
