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
    if (now.empty() || now == attached_set(settings_)) return;
    set_attached_set(settings_, now);
    save_settings(settings_);
    const auto id = profile_for_set(settings_, now);
    log_event("monitors attached: " + std::to_string(now.size()) + (id ? ", profile " + std::to_string(*id) : ""));
    if (id) apply_profile(*id);
}

void Controller::attached_row(std::vector<Item>& items, int id) {
    if (!has(Feature::attached)) return;
    const auto wanted = profile_set(settings_, id);
    const auto now = attached_monitors();
    const auto& shown = wanted.empty() ? now : wanted;
    std::wstring names;
    std::size_t known = 0;
    for (const MonitorState& monitor : state_.monitors) {
        if (std::find(shown.begin(), shown.end(), narrow(monitor.id)) == shown.end()) continue;
        names += (names.empty() ? L"" : L" + ") + monitor.label;
        ++known;
    }
    if (known != shown.size()) names = tr("page_monitors") + L" (" + std::to_wstring(shown.size()) + L")";
    Item item;
    item.kind = Item::Kind::toggle;
    item.id = L"profile.attached." + std::to_wstring(id);
    item.label = tr("attached");
    item.detail = names;
    item.joined = true;
    item.on = !wanted.empty();
    item.toggled = [this, id](bool on) {
        const auto attached = attached_monitors();
        set_profile_set(settings_, id, on ? attached : std::vector<std::string>{});
        if (on) set_attached_set(settings_, attached);  // they are here already: from the next time on
        save_settings(settings_);
        settings_window_.refresh();
    };
    items.push_back(item);
}

}  // namespace monilux
