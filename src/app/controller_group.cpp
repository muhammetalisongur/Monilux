// Monitors that share one slider in the panel, while the others keep their own.
#include "app/controller.h"

#include <algorithm>

#include "app/language.h"
#include "platform/system.h"

namespace monilux {

bool Controller::in_group(const MonitorState& monitor) const {
    return has(Feature::group) && !monitor.hidden && settings_.get_int(monitor_section(monitor.id), "together", 0) != 0;
}

// Empty when fewer than two of them are here now.
std::vector<const MonitorState*> Controller::group() const {
    std::vector<const MonitorState*> members;
    for (const MonitorState& monitor : state_.monitors) {
        if (in_group(monitor)) members.push_back(&monitor);
    }
    if (members.size() < 2) members.clear();
    return members;
}

FlyoutRow Controller::group_row(const std::vector<const MonitorState*>& members) const {
    constexpr std::size_t kFits = 28;  // characters
    std::wstring names;
    int sum = 0;
    for (const MonitorState* member : members) {
        names += (names.empty() ? L"" : L" + ") + member->label;
        sum += member->percent;
    }
    const int count = static_cast<int>(members.size());
    if (names.size() > kFits) names = tr("group") + L" (" + std::to_wstring(count) + L")";
    const bool open = std::find(expanded_.begin(), expanded_.end(), kGroupRow) != expanded_.end();
    return {names, (sum + count / 2) / count, kGroupRow, FlyoutRow::Kind::brightness, true, open};
}

void Controller::group_rows(std::vector<Item>& items) {
    // With two monitors the one slider for all says the same.
    if (!has(Feature::group) || state_.monitors.size() < 3) return;
    const auto members = group();
    std::wstring summary;
    for (const MonitorState* member : members) summary += (summary.empty() ? L"" : L" + ") + member->label;
    if (!section(items, L"fold.group", tr("group"), summary.empty() ? tr("group_detail") : summary, L'\uE71B')) return;
    const std::size_t from = items.size();
    int chosen = 0;
    for (const MonitorState& monitor : state_.monitors) {
        if (monitor.hidden) continue;
        Item item;
        item.kind = Item::Kind::toggle;
        item.id = L"group." + monitor.id;
        item.label = monitor.label;
        item.on = in_group(monitor);
        chosen += item.on;
        item.toggled = [this, id = monitor.id](bool on) {
            store(monitor_section(id), "together", on ? "1" : "");
            flyout_.update(rows(), linked_);
        };
        items.push_back(item);
    }
    Item note;
    note.kind = Item::Kind::note;
    note.id = L"group.note";
    note.label = tr(chosen == 1 ? "group_two" : "group_how");
    items.push_back(note);
    join(items, from);
}

}  // namespace monilux
