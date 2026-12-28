#include "core/awake.h"

#include <algorithm>
#include <charconv>
#include <string>

namespace monilux {
namespace {

constexpr std::uint32_t kMarginMs = 10'000;

// '|' cannot be part of a file name.
void store_apps(Settings& settings, const std::vector<std::string>& apps) {
    std::string text;
    for (const std::string& app : apps) text += (text.empty() ? "" : "|") + app;
    settings.set("awake", "apps", text);
}

std::string lower(std::string_view text) {
    std::string result(text);
    for (char& c : result) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return result;
}

// What holds when no time runs. Earlier versions had no mode for the programs and the full screen.
AwakeMode resting(const Settings& settings, const char* key) {
    const std::string chosen = settings.get("awake", key);
    if (chosen == "auto") return AwakeMode::automatic;
    if (chosen == "off") return AwakeMode::off;
    return awake_apps(settings).empty() && !settings.get_int("awake", "fullscreen", 0) ? AwakeMode::off : AwakeMode::automatic;
}

}  // namespace

std::vector<std::string> awake_apps(const Settings& settings) {
    const std::string text = settings.get("awake", "apps");
    std::vector<std::string> apps;
    for (std::size_t start = 0; start < text.size();) {
        const std::size_t end = std::min(text.find('|', start), text.size());
        if (end > start) apps.push_back(lower(std::string_view(text).substr(start, end - start)));
        start = end + 1;
    }
    return apps;
}

bool keeps_awake(const Settings& settings, std::string_view program) {
    const auto apps = awake_apps(settings);
    return std::find(apps.begin(), apps.end(), lower(program)) != apps.end();
}

void add_awake_app(Settings& settings, std::string_view program) {
    if (program.empty() || program.find('|') != std::string_view::npos || keeps_awake(settings, program)) return;
    auto apps = awake_apps(settings);
    apps.push_back(lower(program));
    store_apps(settings, apps);
}

void remove_awake_app(Settings& settings, std::string_view program) {
    auto apps = awake_apps(settings);
    if (std::erase(apps, lower(program))) store_apps(settings, apps);
}

int awake_minutes(const Settings& settings) { return std::clamp(settings.get_int("awake", "minutes", 60), 1, 24 * 60); }

Awake awake_state(const Settings& settings, std::int64_t now) {
    const std::string mode = settings.get("awake", "mode");
    if (mode == "always") return {AwakeMode::always, 0};
    if (mode != "timed") return {resting(settings, "mode")};
    const std::string text = settings.get("awake", "until");
    std::int64_t until = 0;
    std::from_chars(text.data(), text.data() + text.size(), until);
    // Further away than ever chosen: the clock was set back meanwhile.
    if (until <= now || until > now + 24 * 3600) return {resting(settings, "after")};
    return {AwakeMode::timed, until};
}

void set_awake(Settings& settings, AwakeMode mode, std::int64_t now) {
    const auto name = [](AwakeMode one) {
        return one == AwakeMode::always ? "always" : one == AwakeMode::timed ? "timed" : one == AwakeMode::automatic ? "auto" : "off";
    };
    // After a time the automatic mode goes on; another time in between changes nothing about that.
    if (mode != AwakeMode::timed) settings.set("awake", "after", "");
    else if (const AwakeMode before = awake_state(settings, now).mode; before != AwakeMode::timed) {
        settings.set("awake", "after", before == AwakeMode::automatic ? "auto" : "off");
    }
    settings.set("awake", "mode", name(mode));
    settings.set("awake", "until", mode == AwakeMode::timed ? std::to_string(now + awake_minutes(settings) * 60) : "");
}

std::uint32_t before_screen_off(std::uint32_t timeout, std::uint64_t quiet) {
    const std::uint64_t moment = std::uint64_t{timeout} * 1000 - std::min(timeout * 500u, kMarginMs);
    return quiet >= moment ? 0 : static_cast<std::uint32_t>(std::min<std::uint64_t>(moment - quiet, 0x7FFFFFFF));
}

int idle_off_minutes(const Settings& settings) {
    const int dim = std::clamp(settings.get_int("idle", "minutes", 5), 1, 240);
    return std::max(std::clamp(settings.get_int("idle", "off_minutes", 15), 1, 480), dim + 1);
}

}  // namespace monilux
