#include "core/shortcuts.h"

#include <algorithm>
#include <charconv>

#include "core/profiles.h"

namespace monilux {
namespace {

constexpr const char* kActions[] = {"up", "down", "set", "off"};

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

std::vector<Shortcut> shortcuts(const Settings& settings) {
    std::vector<Shortcut> result;
    for (const int id : stored_ids(settings)) {
        const std::string section = shortcut_section(id);
        Shortcut shortcut;
        shortcut.id = id;
        shortcut.key = settings.get(section, "key");
        const std::string action = settings.get(section, "action", "set");
        for (int i = 0; i < 4; ++i) {
            if (action == kActions[i]) shortcut.action = static_cast<Shortcut::Action>(i);
        }
        shortcut.monitor = settings.get(section, "monitor");
        shortcut.amount = std::clamp(settings.get_int(section, "amount", 50), 0, 100);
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
    settings.set(section, "key", shortcut.key);
    settings.set(section, "action", kActions[static_cast<int>(shortcut.action)]);
    settings.set(section, "monitor", shortcut.monitor);
    settings.set(section, "amount", std::to_string(std::clamp(shortcut.amount, 0, 100)));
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
