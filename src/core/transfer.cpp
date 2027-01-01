#include "core/transfer.h"

#include <algorithm>
#include <set>

#include "core/known_programs.h"
#include "core/monitor_prefs.h"
#include "core/wallpaper_state.h"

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
    for (const char* key : {"day", "found", "told", "installing"}) settings.set("update", key, "");
    // Only what holds without a time: a screen that is kept on now is not a setting.
    if (const std::string mode = settings.get("awake", settings.get("awake", "mode") == "timed" ? "after" : "mode"); mode == "auto" || mode == "off") settings.set("awake", "mode", mode);
    else settings.set("awake", "mode", "");
    settings.set("awake", "after", "");
    settings.set("awake", "until", "");
    // What the monitors of this computer were before the night light.
    settings.set("night", "warm", "");
    for (const char* section : {"wallpaper", "accent", "pointers"}) settings.set(section, "before", "");
    for (const char* section : {"accent", "pointers"}) settings.set(section, "applied", "");
    settings.set("night", "skip", "");
    settings.set("theme", "skip", "");
    settings.set("wallpaper", "recent", "");
    if (!settings.get("wallpaper", "applied").empty()) settings.set("wallpaper", "applied", "again");
    for (const std::string& section : settings.sections()) {
        if (section.starts_with(kMonitor)) settings.set(section, "gains", "");
        if (is_program_section(section)) settings.set(section, "path", "");
    }
    return settings.serialize();
}

bool settings_differ(const Settings& now, const Settings& next) {
    const auto chosen = [](const Settings& from) {
        Settings kept = *Settings::parse(export_settings(from));
        migrate_looks(kept);  // as it will be after the import
        for (const char* section : {"night", "theme", "wallpaper"}) kept.set(section, "applied", "");
        for (const std::string& section : kept.sections()) {
            if (is_program_section(section)) kept.erase_section(section);
            if (!section.starts_with(kMonitor)) continue;
            for (const char* key : {"ddc", "powers"}) kept.set(section, key, "");
        }
        return kept;
    };
    const Settings a = chosen(now), b = chosen(next);
    const auto has_other = [](const Settings& one, const Settings& two) {
        for (const std::string& section : one.sections()) {
            for (const std::string& key : one.keys(section)) {
                if (one.get(section, key) != two.get(section, key)) return true;
            }
        }
        return false;
    };
    return has_other(a, b) || has_other(b, a);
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

void revive_backup(Settings& backup, const Settings& now) {
    for (const char* key : {"day", "found", "told"}) backup.set("update", key, now.get("update", key));
    for (const char* section : {"night", "theme", "accent", "pointers"}) backup.set(section, "applied", "");
    for (const char* section : {"accent", "pointers"}) backup.set(section, "before", "");  // given back by now
    if (!backup.get("wallpaper", "applied").empty()) backup.set("wallpaper", "applied", "again");
}

void keep_own_choices(Settings& imported, const Settings& now) {
    // Monitor codes can do harm: the warning is answered on every computer.
    imported.set("vcp", "accepted", now.get("vcp", "accepted"));
    imported.set("debug", "log", now.get("debug", "log"));
    imported.set("general", "welcomed", "1");
    imported.set("schedule", "applied", "0");
}

}  // namespace monilux
