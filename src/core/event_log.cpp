#include "core/event_log.h"

#include <chrono>
#include <cstdio>
#include <ctime>

#include "core/known_programs.h"

namespace monilux {
namespace {

constexpr std::string_view kIdStart = R"(\\?\DISPLAY#)";

std::string now() {
    const auto at = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(at);
    const auto part = std::chrono::duration_cast<std::chrono::milliseconds>(at.time_since_epoch()).count() % 1000;
    std::tm local{};
    localtime_s(&local, &seconds);
    char text[32];
    std::snprintf(text, sizeof(text), "%02d-%02d %02d:%02d:%02d.%03d", local.tm_mon + 1, local.tm_mday, local.tm_hour,
                  local.tm_min, local.tm_sec, static_cast<int>(part));
    return text;
}

bool personal(std::string_view section, std::string_view key) {
    if (section == "sun") return key == "latitude" || key == "longitude" || key == "place";
    if (section == "wallpaper") return key.starts_with("light") || key.starts_with("dark") || key == "before" || key == "recent";
    if (section == "pointers") return true;  // may lie in a folder of the user
    if (key == "name" || key == "apps") return true;
    return section.starts_with("monitor:") && (key.starts_with("input:") || key.starts_with("wallpaper_"));  // the user's own names
}

}  // namespace

void EventLog::record(bool on) {
    const std::lock_guard lock(mutex_);
    on_ = on;
    if (!on) std::deque<std::string>().swap(lines_);
}

void EventLog::add(std::string_view time, std::string_view line) {
    const std::lock_guard lock(mutex_);
    if (!on_) return;
    if (lines_.size() == kMostLines) lines_.pop_front();
    lines_.push_back(std::string(time) + "  " + std::string(line));
}

std::string EventLog::text() const {
    const std::lock_guard lock(mutex_);
    std::string text;
    for (const std::string& line : lines_) text += line + "\n";
    return text;
}

EventLog& event_log() {
    static EventLog log;
    return log;
}

void log_event(std::string_view line) {
    if (event_log().on()) event_log().add(now(), short_monitor_ids(line));
}

std::string short_monitor_ids(std::string_view text) {
    std::string result;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t start = text.find(kIdStart, at);
        result += text.substr(at, start == std::string_view::npos ? start : start - at);
        if (start == std::string_view::npos) break;
        // \\?\DISPLAY#MODEL#5&1&0&UID1#{class}
        const std::size_t model = start + kIdStart.size();
        const std::size_t instance = text.find('#', model);
        const std::size_t last = instance == std::string_view::npos ? instance : text.find('#', instance + 1);
        if (last == std::string_view::npos) {
            result += "monitor";
            break;
        }
        const std::string_view where = text.substr(instance + 1, last - instance - 1);
        const std::size_t cut = where.rfind('&');
        result += std::string(text.substr(model, instance - model)) + "/";
        result += cut == std::string_view::npos ? where : where.substr(cut + 1);
        const std::size_t end = text.find('}', last);
        at = end == std::string_view::npos ? text.size() : end + 1;
    }
    return result;
}

std::string shareable_settings(const Settings& settings) {
    std::string text;
    for (const std::string& section : settings.sections()) {
        if (is_program_section(section)) continue;  // its very name is one of a program
        text += "[" + short_monitor_ids(section) + "]\n";
        for (const std::string& key : settings.keys(section)) {
            std::string value = short_monitor_ids(settings.get(section, key));
            // A path that a later version keeps under another key stays private too.
            if (!value.empty() && (personal(section, key) || value.find('\\') != std::string::npos)) value = "(hidden)";
            text += short_monitor_ids(key) + "=" + value + "\n";
        }
    }
    return text;
}

}  // namespace monilux
