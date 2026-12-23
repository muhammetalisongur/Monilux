#include "core/i18n.h"

#include <algorithm>

namespace monilux {

std::optional<std::map<std::string, std::string, std::less<>>> parse_catalog(std::string_view text) {
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    std::map<std::string, std::string, std::less<>> result;
    while (!text.empty()) {
        const auto end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty() || line.front() == '#') continue;
        const auto equals = line.find('=');
        if (equals == std::string_view::npos || equals == 0) return std::nullopt;
        result[std::string(line.substr(0, equals))] = std::string(line.substr(equals + 1));
    }
    return result;
}

bool Catalog::load(std::string_view english, std::string_view chosen) {
    auto base = parse_catalog(english);
    const auto other = parse_catalog(chosen);
    if (!base) return false;
    if (other) {
        for (const auto& [key, value] : *other) (*base)[key] = value;
    }
    strings_ = std::move(*base);
    return other.has_value();
}

std::string Catalog::get(std::string_view key) const {
    const auto found = strings_.find(key);
    return found == strings_.end() ? std::string(key) : found->second;
}

std::string match_language(std::string_view tag, const std::vector<std::string>& available) {
    const auto has = [&](std::string_view name) { return std::ranges::find(available, name) != available.end(); };
    if (has(tag)) return std::string(tag);
    const std::string_view primary = tag.substr(0, tag.find('-'));
    if (primary == "zh") {
        const bool traditional = tag.find("Hant") != std::string_view::npos || tag.ends_with("TW") ||
                                 tag.ends_with("HK") || tag.ends_with("MO");
        return !traditional && has("zh-Hans") ? "zh-Hans" : "en";
    }
    if (has(primary)) return std::string(primary);
    for (const auto& name : available) {
        if (std::string_view(name).substr(0, name.find('-')) == primary) return name;
    }
    return "en";
}

}  // namespace monilux
