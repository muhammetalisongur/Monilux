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
    const auto shown = std::count_if(state_.monitors.begin(), state_.monitors.end(), [](const auto& monitor) { return !monitor.hidden; });
    if (count == shown) names = tr("all_monitors");
    else if (count > 2 && names.size() > kFits) names = tr("page_monitors") + L" (" + std::to_wstring(count) + L")";
    const bool open = std::find(expanded_.begin(), expanded_.end(), kGroupRow) != expanded_.end();
    FlyoutRow row{names, (sum + count / 2) / count, kGroupRow, FlyoutRow::Kind::brightness, true, open};
    row.pair = FlyoutRow::Pair::joined;
    return row;
}

// With two monitors the one slider for all says the same; a group that is there can always be parted.
bool Controller::can_group() const {
    const auto shown = std::count_if(state_.monitors.begin(), state_.monitors.end(), [](const auto& monitor) { return !monitor.hidden; });
    return has(Feature::group) && (shown > 2 || !group().empty());
}

FlyoutRow::Pair Controller::pair_state(const MonitorState& monitor) const {
    if (!can_group()) return FlyoutRow::Pair::none;
    if (!group().empty() && in_group(monitor)) return FlyoutRow::Pair::joined;
    return monitor.id == pair_first_ ? FlyoutRow::Pair::marked : FlyoutRow::Pair::free;
}

// The first one is marked, the second joins it, further ones come along. On the shared card the
// button parts them all, on one of its monitors only that one.
void Controller::pair_monitor(const std::wstring& id) {
    const auto put = [this](const std::wstring& monitor, bool in) { settings_.set(monitor_section(monitor), "together", in ? "1" : ""); };
    const auto members = group();
    const bool member = std::any_of(members.begin(), members.end(), [&](const auto* found) { return found->id == id; });
    if (id == kGroupRow || (member && members.size() < 3)) {
        for (const MonitorState& monitor : state_.monitors) put(monitor.id, false);
        std::erase(expanded_, kGroupRow);
    } else if (member) {
        put(id, false);
    } else if (!members.empty()) {
        put(id, true);
    } else if (pair_first_.empty() || pair_first_ == id) {
        pair_first_ = pair_first_.empty() ? id : L"";
        flyout_.update(rows(), linked_);
        return;
    } else {
        for (const MonitorState& monitor : state_.monitors) put(monitor.id, monitor.id == id || monitor.id == pair_first_);
        expanded_.clear();
    }
    pair_first_.clear();
    save_settings(settings_);
    flyout_.update(rows(), linked_);
    settings_window_.refresh();
}

void Controller::group_rows(std::vector<Item>& items) {
    if (!can_group()) return;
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
