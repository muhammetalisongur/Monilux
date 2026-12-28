#include "core/profiles.h"

#include <algorithm>
#include <charconv>

#include "core/shortcuts.h"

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

// '|' cannot be part of a device path either.
std::string joined(const std::vector<std::string>& parts) {
    std::string text;
    for (const std::string& part : parts) text += (text.empty() ? "" : "|") + part;
    return text;
}

std::vector<std::string> split(const std::string& text) {
    std::vector<std::string> parts;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = std::min(text.find('|', at), text.size());
        if (end > at) parts.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    return parts;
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

int profile_number(const Settings& settings, int id) { return settings.get_int(profile_section(id), "number", id); }

int add_profile(Settings& settings) {
    auto ids = profile_ids(settings);
    int id = settings.get_int("profiles", "next", 4);
    for (const int used : ids) id = std::max(id, used + 1);
    int number = 1;
    while (std::any_of(ids.begin(), ids.end(), [&](int used) { return profile_number(settings, used) == number; })) ++number;
    settings.set(profile_section(id), "number", std::to_string(number));
    ids.push_back(id);
    store_ids(settings, ids);
    settings.set("profiles", "next", std::to_string(id + 1));
    return id;
}

void remove_profile(Settings& settings, int id) {
    auto ids = profile_ids(settings);
    std::erase(ids, id);
    store_ids(settings, ids);
    settings.erase_section(profile_section(id));
}

ProfileMonitor profile_monitor(const Settings& settings, int id, const std::string& monitor) {
    const std::string section = profile_section(id);
    ProfileMonitor result;
    result.off = settings.get_int(section, "off:" + monitor, 0) != 0;
    result.level = percent(settings, section, "level:" + monitor);
    if (result.level == 0) result.shade = percent(settings, section, "shade:" + monitor);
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
    put("shade:", wanted.level == 0 && wanted.shade.value_or(0) > 0 ? wanted.shade : std::nullopt);
    put("contrast:", wanted.contrast);
    put("volume:", wanted.volume);
    put("input:", wanted.input);
}

bool profile_has_content(const Settings& settings, int id) {
    const std::string section = profile_section(id);
    if (!settings.get(section, "night").empty() || !settings.get(section, "theme").empty()) return true;
    for (const std::string& key : settings.keys(section)) {
        const bool monitor = key.starts_with("off:") || key.starts_with("level:") || key.starts_with("contrast:") ||
                             key.starts_with("volume:") || key.starts_with("input:");
        if (monitor && !settings.get(section, key).empty()) return true;
    }
    return false;
}

ProfileMonitor values_to_return(const ProfileMonitor& wanted, const ProfileMonitor& now) {
    ProfileMonitor result;
    if (wanted.off) return result;  // switched back on, it shows what it showed
    if (wanted.level) {
        result.level = now.level;
        result.shade = now.shade;
    }
    if (wanted.contrast) result.contrast = now.contrast;
    if (wanted.volume) result.volume = now.volume;
    if (wanted.input) result.input = now.input;
    return result;
}

void keep_first(ProfileMonitor& kept, const ProfileMonitor& later) {
    if (!kept.level) {
        kept.level = later.level;
        kept.shade = later.shade;
    }
    if (!kept.contrast) kept.contrast = later.contrast;
    if (!kept.volume) kept.volume = later.volume;
    if (!kept.input) kept.input = later.input;
}

PowerPlan power_plan(const std::vector<std::wstring>& connected, const std::vector<std::wstring>& wanted_off,
                     const std::vector<std::wstring>& off_before) {
    const auto in = [](const std::vector<std::wstring>& list, const std::wstring& id) {
        return std::find(list.begin(), list.end(), id) != list.end();
    };
    PowerPlan plan;
    // Told again even when already off: the monitor's own buttons may have switched it on.
    for (const std::wstring& id : connected) {
        if (in(wanted_off, id)) plan.sleep.push_back(id);
    }
    plan.off_after = plan.sleep;
    for (const std::wstring& id : off_before) {
        if (!in(wanted_off, id)) plan.wake.push_back(id);
        else if (!in(plan.off_after, id)) plan.off_after.push_back(id);  // off and no longer listed by Windows
    }
    return plan;
}

bool passing_window(std::wstring_view window_class, std::wstring_view program) {
    const auto same = [](std::wstring_view a, std::wstring_view b) {
        return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](wchar_t x, wchar_t y) {
            const auto low = [](wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c - L'A' + L'a') : c; };
            return low(x) == low(y);
        });
    };
    for (const std::wstring_view shell : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"NotifyIconOverflowWindow",
                                          L"TopLevelWindowForOverflowXamlIsland", L"XamlExplorerHostIslandWindow",
                                          L"ForegroundStaging", L"MultitaskingViewFrame", L"TaskSwitcherWnd"}) {
        if (window_class == shell) return true;
    }
    for (const std::wstring_view host : {L"StartMenuExperienceHost.exe", L"SearchHost.exe", L"SearchApp.exe",
                                         L"ShellExperienceHost.exe", L"LockApp.exe"}) {
        if (same(program, host)) return true;
    }
    return false;
}

void release_key(Settings& settings, std::string_view binding) {
    for (KeyOwner owner; !(owner = key_owner(settings, binding)).section.empty();) settings.set(owner.section, owner.key, "");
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

std::vector<std::string> monitor_set(std::vector<std::string> ids) {
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    return ids;
}

std::vector<std::string> profile_set(const Settings& settings, int id) { return split(settings.get(profile_section(id), "attached")); }

void set_profile_set(Settings& settings, int id, const std::vector<std::string>& monitors) {
    const auto wanted = monitor_set(monitors);
    for (const int other : profile_ids(settings)) {
        if (other != id && !wanted.empty() && profile_set(settings, other) == wanted) settings.set(profile_section(other), "attached", "");
    }
    settings.set(profile_section(id), "attached", joined(wanted));
}

std::optional<int> profile_for_set(const Settings& settings, const std::vector<std::string>& monitors) {
    const auto wanted = monitor_set(monitors);
    if (wanted.empty()) return std::nullopt;
    for (const int id : profile_ids(settings)) {
        if (profile_set(settings, id) == wanted) return id;
    }
    return std::nullopt;
}

std::optional<int> profile_for_change(const Settings& settings, const std::vector<std::string>& before, const std::vector<std::string>& now) {
    if (const auto exact = profile_for_set(settings, now)) return exact;
    const auto was = monitor_set(before), is = monitor_set(now);
    std::optional<int> found;
    std::size_t most = 0;
    for (const int id : profile_ids(settings)) {
        const auto wanted = profile_set(settings, id);
        if (wanted.size() <= most || !std::ranges::includes(is, wanted) || std::ranges::includes(was, wanted)) continue;
        found = id;
        most = wanted.size();
    }
    return found;
}

bool any_profile_set(const Settings& settings) {
    const auto ids = profile_ids(settings);
    return std::any_of(ids.begin(), ids.end(), [&](int id) { return !settings.get(profile_section(id), "attached").empty(); });
}

std::vector<std::string> attached_set(const Settings& settings) { return split(settings.get("profiles", "attached")); }

void set_attached_set(Settings& settings, const std::vector<std::string>& monitors) {
    settings.set("profiles", "attached", joined(monitor_set(monitors)));
}

bool profile_here_only(const Settings& settings, int id) {
    const std::string section = profile_section(id);
    return settings.get_int(section, "here_only", 0) != 0 && !settings.get(section, "apps").empty();
}

bool any_profile_here_only(const Settings& settings) {
    const auto ids = profile_ids(settings);
    return std::any_of(ids.begin(), ids.end(), [&](int id) { return profile_here_only(settings, id); });
}

}  // namespace monilux
