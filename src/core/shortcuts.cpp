#include "core/shortcuts.h"

#include <algorithm>
#include <charconv>

#include "core/profiles.h"

namespace monilux {
namespace {

using Action = ShortcutStep::Action;
constexpr const char* kActions[] = {"up", "down", "set", "off", "contrast", "volume", "input", "night", "theme", "profile", "vcp"};

int highest_amount(Action action) {
    switch (action) {
    case Action::input: return 0xFF;
    case Action::night:
    case Action::theme: return 2;
    case Action::profile: return 1'000'000;
    case Action::vcp: return 0xFFFF;
    default: return 100;
    }
}

std::vector<int> stored_ids(const Settings& settings) {
    const std::string text = settings.get("shortcuts", "ids");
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

void store_ids(Settings& settings, const std::vector<int>& ids) {
    std::string text;
    for (const int id : ids) text += (text.empty() ? "" : ",") + std::to_string(id);
    settings.set("shortcuts", "ids", text);
}

}  // namespace

std::string shortcut_section(int id) { return "shortcut:" + std::to_string(id); }

// The first step has plain names, as before there could be more than one.
std::string step_key(const char* name, std::size_t index) {
    return index == 0 ? std::string(name) : name + std::to_string(index + 1);
}

bool Shortcut::repeats() const {
    return !cycle && std::all_of(steps.begin(), steps.end(), [](const ShortcutStep& step) {
        return step.action == Action::up || step.action == Action::down;
    });
}

int default_amount(Action action) {
    switch (action) {
    case Action::up:
    case Action::down: return 10;
    case Action::set:
    case Action::contrast:
    case Action::volume: return 50;
    default: return 0;
    }
}

bool for_a_monitor(Action action) {
    return action != Action::night && action != Action::theme && action != Action::profile;
}

bool needs_monitor(Action action) { return action == Action::input || action == Action::vcp; }

bool external_only(Action action) {
    return for_a_monitor(action) && action != Action::up && action != Action::down && action != Action::set;
}

std::vector<Shortcut> shortcuts(const Settings& settings) {
    std::vector<Shortcut> result;
    for (const int id : stored_ids(settings)) {
        const std::string section = shortcut_section(id);
        Shortcut shortcut;
        shortcut.id = id;
        shortcut.key = settings.get(section, "key");
        shortcut.cycle = settings.get_int(section, "cycle", 0) != 0;
        shortcut.steps.resize(static_cast<std::size_t>(std::clamp(settings.get_int(section, "steps", 1), 1, kMaxSteps)));
        for (std::size_t i = 0; i < shortcut.steps.size(); ++i) {
            ShortcutStep& step = shortcut.steps[i];
            const std::string action = settings.get(section, step_key("action", i), "set");
            for (std::size_t known = 0; known < std::size(kActions); ++known) {
                if (action == kActions[known]) step.action = static_cast<Action>(known);
            }
            step.monitor = settings.get(section, step_key("monitor", i));
            step.amount = std::clamp(settings.get_int(section, step_key("amount", i), default_amount(step.action)), 0,
                                     highest_amount(step.action));
            step.code = std::clamp(settings.get_int(section, step_key("code", i), 0), 0, 0xFF);
        }
        result.push_back(std::move(shortcut));
    }
    return result;
}

int add_shortcut(Settings& settings) {
    auto ids = stored_ids(settings);
    int id = settings.get_int("shortcuts", "next", 1);
    for (const int used : ids) id = std::max(id, used + 1);
    ids.push_back(id);
    store_ids(settings, ids);
    settings.set("shortcuts", "next", std::to_string(id + 1));
    return id;
}

void save_shortcut(Settings& settings, const Shortcut& shortcut) {
    const std::string section = shortcut_section(shortcut.id);
    settings.erase_section(section);  // steps that were taken away leave nothing behind
    settings.set(section, "key", shortcut.key);
    if (shortcut.cycle) settings.set(section, "cycle", "1");
    if (shortcut.steps.size() > 1) settings.set(section, "steps", std::to_string(shortcut.steps.size()));
    for (std::size_t i = 0; i < shortcut.steps.size(); ++i) {
        const ShortcutStep& step = shortcut.steps[i];
        settings.set(section, step_key("action", i), kActions[static_cast<int>(step.action)]);
        settings.set(section, step_key("monitor", i), step.monitor);
        settings.set(section, step_key("amount", i), std::to_string(std::clamp(step.amount, 0, highest_amount(step.action))));
        if (step.action == Action::vcp) settings.set(section, step_key("code", i), std::to_string(step.code));
    }
}

void remove_shortcut(Settings& settings, int id) {
    auto ids = stored_ids(settings);
    std::erase(ids, id);
    store_ids(settings, ids);
    settings.erase_section(shortcut_section(id));
}

KeyOwner key_owner(const Settings& settings, std::string_view binding) {
    if (binding.empty()) return {};
    for (const char* key : {"up", "down", "toggle", "focus"}) {
        if (settings.get("keys", key) == binding) return {"keys", key};
    }
    for (const int id : profile_ids(settings)) {
        if (settings.get(profile_section(id), "key") == binding) return {profile_section(id), "key"};
    }
    for (const int id : stored_ids(settings)) {
        if (settings.get(shortcut_section(id), "key") == binding) return {shortcut_section(id), "key"};
    }
    return {};
}

}  // namespace monilux
