#include "core/clock_schedule.h"

#include <algorithm>
#include <cstdio>

namespace monilux {
namespace {

constexpr int kDay = 24 * 60 * 60;

bool number(std::string_view text, int& value) {
    if (text.empty() || text.size() > 2) return false;
    value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + (c - '0');
    }
    return true;
}

}  // namespace

std::optional<int> parse_time(std::string_view text) {
    const auto at = text.find_first_of(":.");
    int hour = 0, minute = 0;
    if (at == std::string_view::npos) {
        if (!number(text, hour)) return std::nullopt;
    } else if (!number(text.substr(0, at), hour) || text.size() - at - 1 != 2 || !number(text.substr(at + 1), minute)) {
        return std::nullopt;
    }
    if (hour > 23 || minute > 59) return std::nullopt;
    return hour * 60 + minute;
}

std::string format_time(int minute) {
    char text[8];
    std::snprintf(text, sizeof(text), "%02d:%02d", minute / 60 % 24, minute % 60);
    return text;
}

bool twelve_hours(std::wstring_view time_format) {
    bool quoted = false;  // letters inside quotes are plain text
    for (const wchar_t c : time_format) {
        if (c == L'\'') quoted = !quoted;
        if (!quoted && c == L'h') return true;
    }
    return false;
}

int time_rows(int column, bool twelve) { return column == 1 ? 60 : column == 2 ? 2 : twelve ? 12 : 24; }

int time_row(int minute, int column, bool twelve) {
    if (column == 1) return minute % 60;
    return column == 2 ? minute / 720 : minute / 60 % time_rows(0, twelve);
}

int with_time_row(int minute, int column, int row, bool twelve) {
    return minute + (row - time_row(minute, column, twelve)) * (column == 1 ? 1 : column == 2 ? 720 : 60);
}

void add_time(std::vector<int>& times, int minute) {
    const auto at = std::ranges::lower_bound(times, minute);
    if (at == times.end() || *at != minute) times.insert(at, minute);
}

std::vector<int> parse_times(std::string_view list) {
    std::vector<int> times;
    while (!list.empty()) {
        const auto comma = list.find(',');
        if (const auto minute = parse_time(list.substr(0, comma))) add_time(times, *minute);
        list = comma == std::string_view::npos ? std::string_view{} : list.substr(comma + 1);
    }
    return times;
}

std::string format_times(const std::vector<int>& times) {
    std::string list;
    for (const int minute : times) list += (list.empty() ? "" : ",") + format_time(minute);
    return list;
}

std::optional<ClockState> clock_state(const std::vector<int>& times, int second_of_day) {
    if (times.empty()) return std::nullopt;
    const auto next = std::ranges::upper_bound(times, second_of_day / 60);
    const int current = next == times.begin() ? times.back() : *(next - 1);
    const int following = next == times.end() ? times.front() : *next;
    ClockState state;
    state.minute = current;
    state.since_seconds = (second_of_day - current * 60 + kDay) % kDay;
    state.wait_seconds = (following * 60 - second_of_day + kDay - 1) % kDay + 1;
    return state;
}

}  // namespace monilux
