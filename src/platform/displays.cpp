#include "platform/displays.h"

#include <windows.h>

namespace monilux {

std::vector<Display> active_displays() {
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    LONG status = ERROR_INSUFFICIENT_BUFFER;
    // The configuration can change between the two calls.
    while (status == ERROR_INSUFFICIENT_BUFFER) {
        UINT32 path_count = 0, mode_count = 0;
        if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count) != ERROR_SUCCESS) return {};
        paths.resize(path_count);
        modes.resize(mode_count);
        status = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths.data(), &mode_count, modes.data(), nullptr);
        paths.resize(path_count);
        modes.resize(mode_count);
    }
    if (status != ERROR_SUCCESS) return {};

    std::vector<Display> result;
    for (const auto& path : paths) {
        DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
        target.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof(target), path.targetInfo.adapterId,
                         path.targetInfo.id};
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
        source.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(source), path.sourceInfo.adapterId,
                         path.sourceInfo.id};
        if (DisplayConfigGetDeviceInfo(&target.header) != ERROR_SUCCESS ||
            DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS) {
            continue;
        }
        Display display;
        display.id = target.monitorDevicePath;
        display.name = target.monitorFriendlyDeviceName;
        display.gdi_device = source.viewGdiDeviceName;
        const auto technology = target.outputTechnology;
        display.internal = technology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL ||
                           technology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED ||
                           technology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED ||
                           technology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_LVDS;
        const UINT32 mode = path.sourceInfo.modeInfoIdx;
        if (mode < modes.size() && modes[mode].infoType == DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE) {
            display.left = modes[mode].sourceMode.position.x;
        }
        result.push_back(std::move(display));
    }
    return result;
}

std::vector<std::wstring> monitors_of(HWND window) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    std::vector<std::wstring> ids;
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &info)) return ids;
    for (const Display& display : active_displays()) {
        if (display.gdi_device == info.szDevice) ids.push_back(display.id);
    }
    return ids;
}

}  // namespace monilux
