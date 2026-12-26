#include "core/settings.h"

#include <algorithm>
#include <charconv>

namespace monilux {
namespace {

std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) return {};
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

}  // namespace

std::optional<Settings> Settings::parse(std::string_view text) {
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    Settings result;
    std::string section;
    while (!text.empty()) {
        const auto end = text.find('\n');
        const std::string_view line = trim(text.substr(0, end));
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);

        if (line.empty() || line.front() == ';' || line.front() == '#') continue;
        if (line.front() == '[') {
            if (line.back() != ']') return std::nullopt;
            section = line.substr(1, line.size() - 2);
            continue;
        }
        const auto equals = line.find('=');
        if (equals == std::string_view::npos) return std::nullopt;
        const std::string_view key = trim(line.substr(0, equals));
        if (key.empty()) return std::nullopt;
        result.set(section, key, trim(line.substr(equals + 1)));
    }
    return result;
}

std::string Settings::serialize() const {
    std::string out;
    for (const auto& [name, values] : sections_) {
        // The unnamed section sorts first, so it needs no header.
        if (!name.empty()) out += "[" + name + "]\n";
        for (const auto& [key, value] : values) out += key + "=" + value + "\n";
    }
    return out;
}

std::string Settings::get(std::string_view section, std::string_view key, std::string_view fallback) const {
    if (const auto s = sections_.find(section); s != sections_.end()) {
        if (const auto v = s->second.find(key); v != s->second.end()) return v->second;
    }
    return std::string(fallback);
}

int Settings::get_int(std::string_view section, std::string_view key, int fallback) const {
    const std::string text = get(section, key);
    int value = 0;
    const char* const end = text.data() + text.size();
    const auto [stop, error] = std::from_chars(text.data(), end, value);
    return error == std::errc{} && stop == end ? value : fallback;
}

void Settings::set(std::string_view section, std::string_view key, std::string_view value) {
    std::string clean(value);
    std::ranges::replace(clean, '\n', ' ');
    std::ranges::replace(clean, '\r', ' ');
    sections_[std::string(section)][std::string(key)] = std::move(clean);
}

std::vector<std::string> Settings::keys(std::string_view section) const {
    std::vector<std::string> result;
    if (const auto s = sections_.find(section); s != sections_.end()) {
        for (const auto& [key, value] : s->second) result.push_back(key);
    }
    return result;
}

std::vector<std::string> Settings::sections() const {
    std::vector<std::string> result;
    for (const auto& [name, values] : sections_) result.push_back(name);
    return result;
}

void Settings::erase_section(std::string_view section) {
    if (const auto s = sections_.find(section); s != sections_.end()) sections_.erase(s);
}

}  // namespace monilux
