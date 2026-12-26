#include "platform/ddc.h"

#include <lowlevelmonitorconfigurationapi.h>
#include <physicalmonitorenumerationapi.h>

#include <algorithm>
#include <cstdio>

#include "core/event_log.h"

namespace monilux {
namespace {

constexpr int kAttempts = 3;  // a monitor that is waking up may miss a request
constexpr DWORD kRetryMs = 80;

void log_code(const char* what, const std::wstring& id, std::uint8_t code, std::uint32_t value, int attempts, bool done) {
    const DWORD error = GetLastError();
    if (!event_log().on()) return;
    char text[96];
    if (done) std::snprintf(text, sizeof(text), " %02X = %u, attempt %d", code, value, attempts);
    else std::snprintf(text, sizeof(text), " %02X failed, error %08lX", code, error);
    std::string line = what;
    for (const wchar_t letter : id) line += static_cast<char>(letter);  // a device path is ASCII
    log_event(line + text);
}

BOOL CALLBACK collect(HMONITOR monitor, HDC, LPRECT, LPARAM list) {
    reinterpret_cast<std::vector<HMONITOR>*>(list)->push_back(monitor);
    return TRUE;
}

// Device paths of the active monitors of one adapter output, in physical monitor order.
std::vector<std::wstring> active_paths(const wchar_t* gdi_device) {
    std::vector<std::wstring> paths;
    DISPLAY_DEVICEW device{sizeof(device)};
    for (DWORD i = 0; EnumDisplayDevicesW(gdi_device, i, &device, EDD_GET_DEVICE_INTERFACE_NAME); ++i) {
        if (device.StateFlags & DISPLAY_DEVICE_ACTIVE) paths.emplace_back(device.DeviceID);
    }
    return paths;
}

}  // namespace

void Ddc::open(const std::vector<Display>& displays) {
    close();
    std::vector<HMONITOR> screens;
    EnumDisplayMonitors(nullptr, nullptr, collect, reinterpret_cast<LPARAM>(&screens));
    for (const HMONITOR screen : screens) {
        MONITORINFOEXW info{};
        info.cbSize = sizeof(info);
        DWORD count = 0;
        if (!GetMonitorInfoW(screen, &info) || !GetNumberOfPhysicalMonitorsFromHMONITOR(screen, &count) || !count) continue;
        std::vector<PHYSICAL_MONITOR> physical(count);
        if (!GetPhysicalMonitorsFromHMONITOR(screen, count, physical.data())) continue;

        const auto paths = active_paths(info.szDevice);
        for (DWORD i = 0; i < count; ++i) {
            const auto match = i < paths.size()
                ? std::ranges::find_if(displays, [&](const Display& d) { return _wcsicmp(d.id.c_str(), paths[i].c_str()) == 0; })
                : displays.end();
            if (match == displays.end() || match->internal ||
                !monitors_.emplace(match->id, physical[i].hPhysicalMonitor).second) {
                DestroyPhysicalMonitor(physical[i].hPhysicalMonitor);
            }
        }
    }
}

void Ddc::close() {
    for (const auto& [id, handle] : monitors_) DestroyPhysicalMonitor(handle);
    monitors_.clear();
}

std::string Ddc::capabilities(const std::wstring& id) const {
    const auto it = monitors_.find(id);
    DWORD length = 0;
    if (it == monitors_.end() || !GetCapabilitiesStringLength(it->second, &length) || !length) return {};
    std::string text(length, '\0');
    if (!CapabilitiesRequestAndCapabilitiesReply(it->second, text.data(), length)) return {};
    text.resize(strnlen(text.data(), text.size()));
    return text;
}

std::optional<VcpValue> Ddc::get(const std::wstring& id, std::uint8_t code) const {
    const auto it = monitors_.find(id);
    if (it == monitors_.end()) return std::nullopt;
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        DWORD current = 0, maximum = 0;
        if (GetVCPFeatureAndVCPFeatureReply(it->second, code, nullptr, &current, &maximum)) {
            log_code("read ", id, code, current, attempt + 1, true);
            return VcpValue{current, maximum};
        }
        if (attempt + 1 == kAttempts) log_code("read ", id, code, 0, kAttempts, false);
        Sleep(kRetryMs);
    }
    return std::nullopt;
}

bool Ddc::set(const std::wstring& id, std::uint8_t code, std::uint32_t value) const {
    const auto it = monitors_.find(id);
    if (it == monitors_.end()) return false;
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        if (SetVCPFeature(it->second, code, value)) {
            log_code("write ", id, code, value, attempt + 1, true);
            return true;
        }
        if (attempt + 1 == kAttempts) log_code("write ", id, code, value, kAttempts, false);
        Sleep(kRetryMs);
    }
    return false;
}

}  // namespace monilux
