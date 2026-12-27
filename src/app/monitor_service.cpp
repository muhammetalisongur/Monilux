#include "app/monitor_service.h"

#include <objbase.h>

#include <algorithm>
#include <chrono>
#include <future>
#include <memory>

#include "core/event_log.h"
#include "core/monitor_labels.h"
#include "core/vcp.h"

namespace monilux {
namespace {

constexpr DWORD kPresetMs = 400;  // a monitor takes this long to change its colour preset
constexpr DWORD kSettleMs = 1500;  // and this long to load what it kept for that preset, over what was sent
constexpr int kWriteTries = 3;

}  // namespace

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
        panel_.unwatch();
        panel_.disconnect();
        if (com_) CoUninitialize();
    });
}

void MonitorService::refresh() {
    worker_.post("refresh", [this] { read_all(); });
}

void MonitorService::read_details(UINT message, bool colours) {
    worker_.post("details", [this, message, colours] {
        open_ddc();
        auto result = std::make_unique<std::vector<MonitorDetails>>();
        for (const Display& display : active_displays()) {
            if (display.internal) continue;
            auto known = capabilities_.find(display.id);
            if (known == capabilities_.end()) {
                std::string text = ddc_.capabilities(display.id);
                auto parsed = parse_capabilities(text);
                if (!parsed && colours) {  // needed now, not when the user looks
                    Sleep(kSettleMs);
                    text = ddc_.capabilities(display.id);
                    parsed = parse_capabilities(text);
                }
                if (!parsed) {
                    log_event("capabilities unreadable, " + std::to_string(text.size()) + " characters");
                    continue;
                }
                parsed->text = text;
                known = capabilities_.emplace(display.id, *parsed).first;
            }
            const Capabilities& supports = known->second;
            MonitorDetails details;
            details.id = display.id;
            details.capabilities = supports.text;
            const auto percent = [&](std::uint8_t code) -> std::optional<int> {
                if (!supports.supports(code)) return std::nullopt;
                const auto value = ddc_.get(display.id, code);
                if (!value || !value->maximum) return std::nullopt;
                feature_maximum_[display.id + static_cast<wchar_t>(code)] = value->maximum;
                return to_percent(value->current, value->maximum);
            };
            details.contrast = percent(vcp::kContrast);
            details.volume = percent(vcp::kVolume);
            if (supports.supports(vcp::kMute)) {
                if (const auto value = ddc_.get(display.id, vcp::kMute)) details.muted = (value->current & 0xFF) == 1;
            }
            details.colours_read = colours;
            if (colours && supports.supports(vcp::kRed) && supports.supports(vcp::kGreen) && supports.supports(vcp::kBlue)) {
                const auto red = ddc_.get(display.id, vcp::kRed), green = ddc_.get(display.id, vcp::kGreen), blue = ddc_.get(display.id, vcp::kBlue);
                const auto preset = supports.supports(vcp::kPreset) ? ddc_.get(display.id, vcp::kPreset) : std::nullopt;
                if (red && green && blue && green->current && blue->current) {
                    details.gains = Gains{preset ? preset->current & 0xFF : 0, red->current, green->current, blue->current};
                }
                details.colours_missed = !red || !green || !blue;
            }
            details.power = power_support(supports);
            details.reset = factory_reset_code(supports).value_or(0);
            if (supports.inputs.size() > 1) {
                if (const auto value = ddc_.get(display.id, vcp::kInput)) {
                    details.input = static_cast<int>(value->current & 0xFF);
                    details.inputs = supports.inputs;
                }
            }
            result->push_back(std::move(details));
        }
        if (PostMessageW(window_, message, 0, reinterpret_cast<LPARAM>(result.get()))) result.release();
    });
}

void MonitorService::set_feature(const std::wstring& id, std::uint8_t code, int percent) {
    const std::string key = "feature:" + std::to_string(code) + ":" + std::to_string(std::hash<std::wstring>{}(id));
    worker_.post(key, [this, id, code, percent] {
        open_ddc();
        auto known = feature_maximum_.find(id + static_cast<wchar_t>(code));
        if (known == feature_maximum_.end()) {  // a profile may write what was never read
            const auto value = ddc_.get(id, code);
            if (!value || !value->maximum) return;
            known = feature_maximum_.emplace(id + static_cast<wchar_t>(code), value->maximum).first;
        }
        ddc_.set(id, code, from_percent(percent, known->second));
    });
}

bool MonitorService::write_gains(const std::wstring& id, const Gains& gains) {
    const bool red = ddc_.set(id, vcp::kRed, gains.red), green = ddc_.set(id, vcp::kGreen, gains.green);
    return ddc_.set(id, vcp::kBlue, gains.blue) && red && green;
}

void MonitorService::tell_colours(const std::wstring& id, Colours outcome, UINT message) {
    if (!message) return;
    auto name = std::make_unique<std::wstring>(id);
    if (PostMessageW(window_, message, static_cast<WPARAM>(outcome), reinterpret_cast<LPARAM>(name.get()))) name.release();
}

void MonitorService::set_gains(const std::wstring& id, const Gains& gains, bool back, UINT message) {
    worker_.post("gains:" + std::to_string(std::hash<std::wstring>{}(id)), [this, id, gains, back, message] {
        open_ddc();
        if (!back) {
            if (!warm_.contains(id)) {
                auto [entry, added] = warming_.try_emplace(id);
                Warming& warming = entry->second;
                if (added) {
                    warming.green = ddc_.get(id, vcp::kGreen);
                    warming.blue = ddc_.get(id, vcp::kBlue);
                }
                warming.wanted = gains;
                warming.tries = kWriteTries;
                warming.at = GetTickCount64();
                check_gains(id, message);
            }
            write_gains(id, gains);  // one that is warm already needs no look: a slider must not wait
            return;
        }
        warm_.erase(id);
        warming_.erase(id);
        for (int tries = kWriteTries; tries > 0; --tries) {
            const bool sent = write_gains(id, gains);
            Sleep(kPresetMs);  // the change of a colour may still be moving it to another preset
            const auto preset = gains.preset ? ddc_.get(id, vcp::kPreset) : std::nullopt;
            if (preset && (preset->current & 0xFF) != gains.preset && !ddc_.set(id, vcp::kPreset, gains.preset)) continue;
            const auto green = ddc_.get(id, vcp::kGreen), blue = ddc_.get(id, vcp::kBlue);
            if (sent && green && blue && green->current == gains.green && blue->current == gains.blue) return tell_colours(id, Colours::back, message);
        }
        tell_colours(id, Colours::lost, message);
    });
}

// Behind the writes for the other monitors, so that they all change together. What is sent while
// a monitor moves to another preset can be lost: it is sent again then.
void MonitorService::check_gains(const std::wstring& id, UINT message) {
    worker_.post("gains-check:" + std::to_string(std::hash<std::wstring>{}(id)), [this, id, message] {
        const auto found = warming_.find(id);
        if (found == warming_.end()) return;  // has its own colours again
        Warming& warming = found->second;
        if (const ULONGLONG passed = GetTickCount64() - warming.at; passed < kSettleMs) Sleep(static_cast<DWORD>(kSettleMs - passed));
        const auto green = ddc_.get(id, vcp::kGreen), blue = ddc_.get(id, vcp::kBlue);
        if (green && blue && green->current == warming.wanted.green && blue->current == warming.wanted.blue) {
            warm_.insert(id);
            warming_.erase(found);
            return;
        }
        if (--warming.tries > 0) {
            write_gains(id, warming.wanted);
            warming.at = GetTickCount64();
            return check_gains(id, message);
        }
        const bool same = green && blue && warming.green && warming.blue && green->current == warming.green->current && blue->current == warming.blue->current;
        warming_.erase(found);
        if (same) tell_colours(id, Colours::refused, message);
    });
}

void MonitorService::set_raw(const std::wstring& id, std::uint8_t code, std::uint32_t value) {
    const std::string key = "raw:" + std::to_string(code) + ":" + std::to_string(std::hash<std::wstring>{}(id));
    worker_.post(key, [this, id, code, value] {
        open_ddc();
        ddc_.set(id, code, value);
    });
}

void MonitorService::send_code(const std::wstring& id, std::uint8_t code, std::uint32_t value, UINT message) {
    // Its own place in the queue: a key may send the same code twice with different values.
    worker_.post("code" + std::to_string(++codes_sent_), [this, id, code, value, message] {
        open_ddc();
        const bool accepted = ddc_.set(id, code, value);
        if (!message) return;
        Sleep(300);
        const auto now = accepted ? ddc_.get(id, code) : std::nullopt;
        PostMessageW(window_, message, accepted, now ? static_cast<LPARAM>(now->current) : -1);
    });
}

void MonitorService::set_off_values(const std::map<std::wstring, std::uint32_t>& values) {
    worker_.post("off-values", [this, values] { off_values_ = values; });
}

void MonitorService::try_full_off(const std::wstring& id, UINT message) {
    worker_.post("full-off-trial", [this, id, message] {
        open_ddc();
        auto result = FullOffTrial::stayed_on;
        if (ddc_.set(id, vcp::kPower, vcp::kPowerFull)) {
            Sleep(3000);
            const auto off = ddc_.get(id, vcp::kPower);
            if (!off || off->current != vcp::kPowerOn) result = FullOffTrial::stuck;
            Sleep(3000);
            // It can leave Windows' list and come back, so its handle is looked up every time.
            for (int attempt = 0; attempt < 6; ++attempt) {
                ddc_.open(active_displays());
                ddc_.set(id, vcp::kPower, vcp::kPowerOn);
                Sleep(1500);
                const auto now = ddc_.get(id, vcp::kPower);
                if (!now || now->current != vcp::kPowerOn) continue;
                if (result == FullOffTrial::stuck) result = FullOffTrial::woke;
                break;
            }
        }
        PostMessageW(window_, message, static_cast<WPARAM>(result), 0);
    });
}

void MonitorService::factory_reset(const std::wstring& id, std::uint8_t code, UINT message) {
    worker_.post("factory", [this, id, code, message] {
        open_ddc();
        warm_.erase(id);
        warming_.erase(id);
        auto result = std::make_unique<FactoryResult>();
        result->id = id;
        result->accepted = ddc_.set(id, code, 1);
        if (result->accepted) {
            // It is busy for a moment; a full reset may even leave Windows' list and come back.
            Sleep(code == kResetAll ? 6000 : 2000);
            if (code == kResetAll) ddc_.open(active_displays());
            const auto percent = [&](std::uint8_t feature) -> std::optional<int> {
                const auto known = capabilities_.find(id);
                if (known != capabilities_.end() && !known->second.supports(feature)) return std::nullopt;
                const auto value = ddc_.get(id, feature);
                return value && value->maximum ? std::optional(to_percent(value->current, value->maximum)) : std::nullopt;
            };
            result->brightness = percent(vcp::kBrightness);
            result->contrast = percent(vcp::kContrast);
            result->volume = percent(vcp::kVolume);
        }
        if (PostMessageW(window_, message, 0, reinterpret_cast<LPARAM>(result.get()))) result.release();
    });
}

void MonitorService::displays_changed() {
    worker_.post("displays", [this] {
        ddc_.close();
        open_ = false;
        warm_.clear();
        warming_.clear();
    });
}

void MonitorService::release_panel() {
    worker_.post("release", [this] { panel_.disconnect(); });
}

void MonitorService::open_ddc() {
    if (open_) return;
    ddc_.open(active_displays());
    open_ = true;
}

void MonitorService::write_power(const std::vector<std::wstring>& ids, bool on) {
    open_ddc();
    for (const auto& id : ids) {
        const auto off = off_values_.find(id);
        const std::uint32_t value = on ? vcp::kPowerOn : off != off_values_.end() ? off->second : vcp::kPowerSleep;
        if (!ddc_.set(id, vcp::kPower, value)) {
            ddc_.open(active_displays());
            ddc_.set(id, vcp::kPower, value);
        }
    }
}

// Off and on share a key: a quick unlock replaces a pending power off.
void MonitorService::set_power(const std::vector<std::wstring>& ids, bool on, DWORD delay_ms) {
    worker_.post("power", [this, ids, on, delay_ms] {
        if (delay_ms) Sleep(delay_ms);  // monitors and driver are still waking after unlock
        write_power(ids, on);
    });
}

void MonitorService::toggle_power(const std::vector<std::wstring>& ids) {
    worker_.post("power", [this, ids] {
        open_ddc();
        bool any_on = false;
        for (const auto& id : ids) {
            const auto state = ddc_.get(id, vcp::kPower);
            if (state && state->current == vcp::kPowerOn) any_on = true;
        }
        write_power(ids, !any_on);
    });
}

void MonitorService::set_profile_power(const std::vector<std::wstring>& on, const std::vector<std::wstring>& off) {
    // Each call gets its own place in the queue: a later one must not swallow a wake-up.
    worker_.post("profile-power" + std::to_string(++profile_power_), [this, on, off] {
        if (!on.empty()) {
            write_power(on, true);
            Sleep(1500);  // a waking monitor ignores the levels sent to it at once
        }
        if (!off.empty()) write_power(off, false);
    });
}

void MonitorService::flush() {
    const auto done = std::make_shared<std::promise<void>>();
    auto finished = done->get_future();
    worker_.post("flush", [done] { done->set_value(); });
    finished.wait_for(std::chrono::seconds(4));
}

void MonitorService::watch_panel(bool watch, UINT message) {
    worker_.post("watch", [this, watch, message] {
        if (watch) panel_.watch(window_, message);
        else panel_.unwatch();
    });
}

void MonitorService::read_panel(UINT message) {
    worker_.post("read_panel", [this, message] {
        if (const auto level = panel_.level()) PostMessageW(window_, message, static_cast<WPARAM>(*level), 0);
    });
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
        } else if (const auto value = ddc_.get(display.id, vcp::kBrightness)) {
            maximum_[display.id] = value->maximum;
            percent = to_percent(value->current, value->maximum);
        }
        const bool software = !percent && !display.internal;
        if (!percent && !software) continue;  // no brightness control
        shown.push_back(display);
        snapshot->monitors.push_back({display.id, L"", percent.value_or(100), display.internal, L"", false, software});
        names.push_back(!display.name.empty() ? display.name : display.internal ? L"Built-in display" : L"Monitor");
        lefts.push_back(display.left);
    }
    const auto labels = monitor_labels(names, lefts);
    for (std::size_t i = 0; i < labels.size(); ++i) snapshot->monitors[i].label = snapshot->monitors[i].default_label = labels[i];

    std::vector<std::size_t> order(shown.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::ranges::stable_sort(order, {}, [&](std::size_t i) { return shown[i].left; });
    std::vector<MonitorState> sorted;
    for (const std::size_t i : order) sorted.push_back(snapshot->monitors[i]);
    snapshot->monitors = std::move(sorted);
    // Also when the built-in screen shows nothing: Windows still keeps its level, the
    // brightness keys move it and the indicator on screen shows it.
    snapshot->panel = panel_.level();

    if (PostMessageW(window_, message_, 0, reinterpret_cast<LPARAM>(snapshot.get()))) snapshot.release();
}

}  // namespace monilux
