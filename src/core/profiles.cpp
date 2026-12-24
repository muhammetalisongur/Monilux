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
    for (const char* key : {"name", "saved", "night", "theme", "key"}) settings.set(profile_section(id), key, "");
}

}  // namespace monilux
