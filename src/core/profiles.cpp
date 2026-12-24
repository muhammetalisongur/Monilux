#include "core/profiles.h"

#include <algorithm>
#include <charconv>

namespace monilux {
namespace {

void store_ids(Settings& settings, const std::vector<int>& ids) {
    std::string text;
    for (const int id : ids) text += (text.empty() ? "" : ",") + std::to_string(id);
    settings.set("profiles", "ids", text);
}

std::string lower(std::string_view text) {
    std::string result(text);
    for (char& c : result) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return result;
}

// '|' cannot be part of a file name.
void store_apps(Settings& settings, int id, const std::vector<std::string>& apps) {
    std::string text;
    for (const std::string& app : apps) text += (text.empty() ? "" : "|") + app;
    settings.set(profile_section(id), "apps", text);
}

std::optional<int> percent(const Settings& settings, const std::string& section, const std::string& key) {
    const int value = settings.get_int(section, key, -1);
    return value < 0 ? std::nullopt : std::optional<int>(std::min(value, 100));
}

}  // namespace

std::vector<int> profile_ids(const Settings& settings) {
    const std::string text = settings.get("profiles", "ids", "1,2,3");
    std::vector<int> ids;
    for (std::size_t start = 0; start < text.size();) {
        const std::size_t end = std::min(text.find(',', start), text.size());
        int id = 0;
        const auto parsed = std::from_chars(text.data() + start, text.data() + end, id);
        if (parsed.ec == std::errc() && id > 0 && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
        start = end + 1;
    }
    return ids;
}

std::string profile_section(int id) { return "profile:" + std::to_string(id); }

int add_profile(Settings& settings) {
    auto ids = profile_ids(settings);
    int id = settings.get_int("profiles", "next", 4);
    for (const int used : ids) id = std::max(id, used + 1);
    ids.push_back(id);
    store_ids(settings, ids);
    settings.set("profiles", "next", std::to_string(id + 1));
    return id;
}

void remove_profile(Settings& settings, int id) {
    auto ids = profile_ids(settings);
    std::erase(ids, id);
    store_ids(settings, ids);
    // The id is not used again, so what was kept per monitor is never read again.
    for (const char* key : {"name", "saved", "night", "theme", "key", "icon", "apps", "minutes"}) {
        settings.set(profile_section(id), key, "");
    }
}

ProfileMonitor profile_monitor(const Settings& settings, int id, const std::string& monitor) {
    const std::string section = profile_section(id);
    ProfileMonitor result;
    result.off = settings.get_int(section, "off:" + monitor, 0) != 0;
    result.level = percent(settings, section, "level:" + monitor);
    result.contrast = percent(settings, section, "contrast:" + monitor);
    result.volume = percent(settings, section, "volume:" + monitor);
    if (const int input = settings.get_int(section, "input:" + monitor, -1); input >= 0) result.input = input;
    return result;
}

void set_profile_monitor(Settings& settings, int id, const std::string& monitor, const ProfileMonitor& wanted) {
    const std::string section = profile_section(id);
    const auto put = [&](const char* key, std::optional<int> value) {
        settings.set(section, key + monitor, value ? std::to_string(*value) : "");
    };
    put("off:", wanted.off ? std::optional<int>(1) : std::nullopt);
    put("level:", wanted.level);
    put("contrast:", wanted.contrast);
    put("volume:", wanted.volume);
    put("input:", wanted.input);
    if (wanted.touches()) settings.set(section, "saved", "1");
}

bool profile_has_content(const Settings& settings, int id) {
    const std::string section = profile_section(id);
    return settings.get_int(section, "saved", 0) != 0 || !settings.get(section, "night").empty() ||
           !settings.get(section, "theme").empty();
}

std::vector<bool> keep_one_on(std::vector<bool> off) {
    if (!off.empty() && std::find(off.begin(), off.end(), false) == off.end()) off.front() = false;
    return off;
}

int profile_icon(const Settings& settings, int id) {
    const int chosen = settings.get_int(profile_section(id), "icon", -1);
    if (chosen >= 0 && chosen < kProfileIcons) return chosen;
    return (std::max(id, 1) - 1) % kProfileIcons;
}

wchar_t profile_glyph(int icon) {
    // Briefcase, film, game pad, sun, moon, book, microphone, music, code, coffee.
    constexpr wchar_t kGlyphs[kProfileIcons] = {0xE821, 0xE8B2, 0xE7FC, 0xE706, 0xE708, 0xE736, 0xE720, 0xEC4F, 0xE943, 0xEC32};
    return kGlyphs[std::clamp(icon, 0, kProfileIcons - 1)];
}

std::vector<std::string> profile_apps(const Settings& settings, int id) {
    const std::string text = settings.get(profile_section(id), "apps");
    std::vector<std::string> apps;
    for (std::size_t start = 0; start < text.size();) {
        const std::size_t end = std::min(text.find('|', start), text.size());
        if (end > start) apps.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return apps;
}

void add_profile_app(Settings& settings, int id, std::string_view program) {
    const std::string name = lower(program);
    if (name.empty() || name.find('|') != std::string::npos) return;
    // A program brings up one profile only: the one it was given to last.
    for (const int other : profile_ids(settings)) remove_profile_app(settings, other, name);
    auto apps = profile_apps(settings, id);
    apps.push_back(name);
    store_apps(settings, id, apps);
}

void remove_profile_app(Settings& settings, int id, std::string_view program) {
    auto apps = profile_apps(settings, id);
    if (std::erase(apps, lower(program))) store_apps(settings, id, apps);
}

std::optional<int> profile_for_app(const Settings& settings, std::string_view program) {
    const std::string name = lower(program);
    for (const int id : profile_ids(settings)) {
        const auto apps = profile_apps(settings, id);
        if (std::find(apps.begin(), apps.end(), name) != apps.end()) return id;
    }
    return std::nullopt;
}

bool any_profile_apps(const Settings& settings) {
    const auto ids = profile_ids(settings);
    return std::any_of(ids.begin(), ids.end(), [&](int id) { return !settings.get(profile_section(id), "apps").empty(); });
}

}  // namespace monilux
