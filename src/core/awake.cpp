#include "core/awake.h"

#include <algorithm>
#include <charconv>
#include <string>

namespace monilux {
namespace {

constexpr std::uint32_t kMarginMs = 10'000;

}  // namespace

int awake_minutes(const Settings& settings) { return std::clamp(settings.get_int("awake", "minutes", 60), 1, 24 * 60); }

Awake awake_state(const Settings& settings, std::int64_t now) {
    const std::string mode = settings.get("awake", "mode");
    if (mode == "always") return {AwakeMode::always, 0};
    if (mode != "timed") return {};
    const std::string text = settings.get("awake", "until");
    std::int64_t until = 0;
    std::from_chars(text.data(), text.data() + text.size(), until);
    // Further away than ever chosen: the clock was set back meanwhile.
    if (until <= now || until > now + 24 * 3600) return {};
    return {AwakeMode::timed, until};
}

void set_awake(Settings& settings, AwakeMode mode, std::int64_t now) {
    settings.set("awake", "mode", mode == AwakeMode::always ? "always" : mode == AwakeMode::timed ? "timed" : "");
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
