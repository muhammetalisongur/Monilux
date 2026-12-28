#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/settings.h"

namespace monilux {

// Keeping the screen on: not at all, until a moment, for good, or while a chosen program runs or an
// application fills the screen. Kept in the settings, so that
// it survives a restart.
enum class AwakeMode { off, timed, always, automatic };
struct Awake {
    AwakeMode mode = AwakeMode::off;
    std::int64_t until = 0;  // unix seconds, for a while only
};
Awake awake_state(const Settings& settings, std::int64_t now);  // once its time is up, what was chosen before
void set_awake(Settings& settings, AwakeMode mode, std::int64_t now);
int awake_minutes(const Settings& settings);  // how long "for a while" is

// Programs that keep the screen on for as long as they run. File names, in lower case.
std::vector<std::string> awake_apps(const Settings& settings);
void add_awake_app(Settings& settings, std::string_view program);
void remove_awake_app(Settings& settings, std::string_view program);
bool keeps_awake(const Settings& settings, std::string_view program);

// Windows turns the screen off after `timeout` seconds without use. Milliseconds until shortly
// before that when the last use was `quiet` milliseconds ago; 0 when it is that moment now.
std::uint32_t before_screen_off(std::uint32_t timeout, std::uint64_t quiet);

// Minutes without use after which idle screens are turned off: always later than the dimming.
int idle_off_minutes(const Settings& settings);

}  // namespace monilux
