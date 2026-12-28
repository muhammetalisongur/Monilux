// A profile that is applied when its set of monitors is attached.
#include "app/controller.h"

#include <algorithm>

#include "app/language.h"
#include "core/event_log.h"
#include "platform/displays.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr UINT kSettleMs = 8000;  // monitors come one by one, and wake up slowly

bool holds(const std::vector<std::string>& ids, const std::string& id) { return std::ranges::find(ids, id) != ids.end(); }

}  // namespace

// What Windows shows a picture on, and what a profile has switched off: that is still attached.
std::vector<std::string> Controller::attached_monitors() const {
    std::vector<std::string> ids;
    for (const Display& display : active_displays()) ids.push_back(narrow(display.id));
    if (ids.empty()) return ids;  // between two sets, or no picture at all
    for (const std::wstring& id : profile_off_) ids.push_back(narrow(id));
    return monitor_set(std::move(ids));
}

void Controller::watch_attached() {
    KillTimer(window_, kAttachedTimer);
    if (has(Feature::attached) && any_profile_set(settings_)) SetCoalescableTimer(window_, kAttachedTimer, kSettleMs, nullptr, 1000);
}

void Controller::on_attached_timer() {
    KillTimer(window_, kAttachedTimer);
    // Dark screens may leave the list without being unplugged. Whatever ends this looks again.
    if (locked_ || dimmed_ || presenting_ || !screens_on_ || !has(Feature::attached) || !any_profile_set(settings_)) return;
    const auto now = attached_monitors();
    const auto before = attached_set(settings_);
    if (now.empty() || now == before) return;
    set_attached_set(settings_, now);
    save_settings(settings_);
    const auto id = profile_for_change(settings_, before, now);
    log_event("monitors attached: " + std::to_string(now.size()) + (id ? ", profile " + std::to_string(*id) : ""));
    if (id) apply_profile(*id);
}

void Controller::attached_row(std::vector<Item>& items, int id) {
    if (!has(Feature::attached)) return;
    const auto wanted = profile_set(settings_, id);
    const auto now = attached_monitors();
    const auto choose = [this, id, now](const std::vector<std::string>& chosen) {
        set_profile_set(settings_, id, chosen);
        if (!chosen.empty()) set_attached_set(settings_, now);  // they are here already: from the next time on
        save_settings(settings_);
        settings_window_.refresh();
    };
    Item item;
    item.kind = Item::Kind::toggle;
    item.id = L"profile.attached." + std::to_wstring(id);
    item.label = tr("attached");
    item.detail = tr("attached_detail");
    item.joined = true;
    item.on = !wanted.empty();
    item.toggled = [choose, now](bool on) { choose(on ? now : std::vector<std::string>{}); };
    items.push_back(item);
    if (wanted.empty()) return;

    // A card for each monitor, chosen ones that are not attached now among them.
    std::vector<std::string> ids;
    for (const MonitorState& monitor : state_.monitors) {
        const std::string known = narrow(monitor.id);
        if (holds(now, known) || holds(wanted, known)) ids.push_back(known);
    }
    for (const auto* more : {&now, &wanted}) {
        for (const std::string& other : *more) {
            if (!holds(ids, other)) ids.push_back(other);
        }
    }
    Item cards;
    cards.kind = Item::Kind::choice;
    cards.id = L"profile.monitors." + std::to_wstring(id);
    cards.joined = true;
    cards.grid = true;
    cards.stays = true;
    cards.selected = -1;
    cards.picture_width = 190;
    cards.picture_height = 46;
    for (const std::string& known : ids) {
        cards.options.push_back(monitor_name(known));
        cards.marks.push_back(holds(wanted, known));
    }
    cards.changed = [choose, ids, wanted](int index) {
        auto chosen = wanted;
        if (!std::erase(chosen, ids[index])) chosen.push_back(ids[index]);
        choose(chosen);
    };
    items.push_back(cards);
}

}  // namespace monilux
