#include "app/monitor_service.h"

#include <objbase.h>

#include <algorithm>
#include <memory>

#include "core/monitor_labels.h"
#include "core/vcp.h"

namespace monilux {

MonitorService::MonitorService(HWND window, UINT message) : window_(window), message_(message) {
    worker_.post("com", [this] {
        com_ = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        if (com_) {
            CoInitializeSecurity(nullptr, -1, nullptr, nullptr, RPC_C_AUTHN_LEVEL_DEFAULT,
                                 RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE, nullptr);
        }
    });
}

MonitorService::~MonitorService() {
    worker_.post("close", [this] {
        ddc_.close();
        panel_.disconnect();
        if (com_) CoUninitialize();
    });
}

void MonitorService::refresh() {
    worker_.post("refresh", [this] { read_all(); });
}

void MonitorService::displays_changed() {
    worker_.post("displays", [this] {
        ddc_.close();
        open_ = false;
    });
}

void MonitorService::release_panel() {
    worker_.post("release", [this] { panel_.disconnect(); });
}

void MonitorService::set_brightness(const std::wstring& id, bool internal, int percent) {
    const std::string key = "brightness:" + std::to_string(std::hash<std::wstring>{}(id));
    worker_.post(key, [this, id, internal, percent] {
        if (internal) {
            panel_.set(percent);
            return;
        }
        if (!open_) {
            ddc_.open(active_displays());
            open_ = true;
        }
        const auto known = maximum_.find(id);
        const std::uint32_t value = from_percent(percent, known == maximum_.end() ? 100 : known->second);
        if (!ddc_.set(id, vcp::kBrightness, value)) {
            // The handle may be stale, for example after sleep.
            ddc_.open(active_displays());
            ddc_.set(id, vcp::kBrightness, value);
        }
    });
}

void MonitorService::read_all() {
    const auto displays = active_displays();
    ddc_.open(displays);
    open_ = true;

    auto snapshot = std::make_unique<Snapshot>();
    std::vector<std::wstring> names;
    std::vector<int> lefts;
    std::vector<Display> shown;
    for (const Display& display : displays) {
        std::optional<int> percent;
        if (display.internal) {
            percent = panel_.level();
            snapshot->panel = percent;
        } else if (const auto value = ddc_.get(display.id, vcp::kBrightness)) {
            maximum_[display.id] = value->maximum;
            percent = to_percent(value->current, value->maximum);
        }
        if (!percent) continue;  // no brightness control
        shown.push_back(display);
        snapshot->monitors.push_back({display.id, L"", *percent, display.internal});
        names.push_back(!display.name.empty() ? display.name : display.internal ? L"Built-in display" : L"Monitor");
        lefts.push_back(display.left);
    }
    const auto labels = monitor_labels(names, lefts);
    for (std::size_t i = 0; i < labels.size(); ++i) snapshot->monitors[i].label = labels[i];

    std::vector<std::size_t> order(shown.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::ranges::stable_sort(order, {}, [&](std::size_t i) { return shown[i].left; });
    std::vector<MonitorState> sorted;
    for (const std::size_t i : order) sorted.push_back(snapshot->monitors[i]);
    snapshot->monitors = std::move(sorted);

    if (PostMessageW(window_, message_, 0, reinterpret_cast<LPARAM>(snapshot.get()))) snapshot.release();
}

}  // namespace monilux
