#include "core/transfer.h"

#include <algorithm>
#include <set>

#include "core/monitor_prefs.h"

namespace monilux {
namespace {

constexpr std::string_view kMonitor = "monitor:";

// Every monitor the settings say something about.
std::set<std::string> known_monitors(const Settings& settings) {
    std::set<std::string> ids;
    for (const std::string& section : settings.sections()) {
        if (section.starts_with(kMonitor)) ids.insert(section.substr(kMonitor.size()));
        if (!section.starts_with("entry:") && !section.starts_with("profile:")) continue;
        for (const std::string& key : settings.keys(section)) {
            if (const auto colon = key.find(':'); colon != std::string::npos) ids.insert(key.substr(colon + 1));
        }
    }
    return ids;
}

}  // namespace

std::string export_settings(Settings settings) {
    settings.set("schedule", "applied", "0");
    settings.set("update", "day", "");
    settings.set("awake", "mode", "");
    settings.set("awake", "until", "");
    // What the monitors of this computer were before the night light.
    settings.set("night", "warm", "");
    for (const std::string& section : settings.sections()) {
        if (section.starts_with(kMonitor)) settings.set(section, "gains", "");
    }
    return settings.serialize();
}

std::optional<Settings> import_settings(std::string_view text) {
    auto parsed = Settings::parse(text);
    if (!parsed) return std::nullopt;
    for (const char* section : {"general", "schedule", "features", "keys", "profiles", "flyout"}) {
        if (!parsed->keys(section).empty()) return parsed;
    }
    return std::nullopt;
}

void adapt_monitors(Settings& settings, const std::vector<std::string>& connected) {
    const auto known = known_monitors(settings);
    std::vector<std::string> free;
    for (const std::string& id : connected) {
        if (!known.contains(id)) free.push_back(id);
    }
    std::string text = settings.serialize();
    bool changed = false;
    for (const std::string& old : known) {
        if (std::find(connected.begin(), connected.end(), old) != connected.end()) continue;
        const auto same = std::find_if(free.begin(), free.end(), [&](const std::string& id) {
            return !monitor_model(old).empty() && monitor_model(id) == monitor_model(old);
        });
        if (same == free.end()) continue;
        // It stands in section names, keys and values alike.
        for (std::size_t at = 0; (at = text.find(old, at)) != std::string::npos; at += same->size()) text.replace(at, old.size(), *same);
        free.erase(same);
        changed = true;
    }
    if (!changed) return;
    if (auto parsed = Settings::parse(text)) settings = std::move(*parsed);
}

void keep_own_choices(Settings& imported, const Settings& now) {
    // Monitor codes can do harm: the warning is answered on every computer.
    imported.set("vcp", "accepted", now.get("vcp", "accepted"));
    imported.set("debug", "log", now.get("debug", "log"));
    imported.set("general", "welcomed", "1");
    imported.set("schedule", "applied", "0");
}

}  // namespace monilux
