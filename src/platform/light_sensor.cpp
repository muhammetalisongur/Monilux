#include "platform/light_sensor.h"

#include <cfgmgr32.h>

#include <winrt/Windows.Devices.Sensors.h>
#include <winrt/Windows.Foundation.h>

#include <algorithm>
#include <memory>

namespace monilux {
namespace {

using winrt::Windows::Devices::Sensors::LightSensor;

LightSensor find_sensor() {
    try {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
    } catch (const winrt::hresult_error&) {  // the thread already has one
    }
    try {
        return LightSensor::GetDefault();
    } catch (const winrt::hresult_error&) {
        return nullptr;
    }
}

// Asking Windows.Devices.Sensors costs memory and threads that stay; most computers have no
// sensor of any kind, which the device list tells for nothing.
bool any_sensor_device() {
    static constexpr GUID kClasses[] = {
        {0xBA1BB692, 0x9B7A, 0x4833, {0x9A, 0x1E, 0x52, 0x5E, 0xD1, 0x34, 0xE7, 0xE2}},   // GUID_DEVINTERFACE_SENSOR
        {0x97F115C8, 0x599A, 0x4153, {0x88, 0x94, 0xD2, 0xD1, 0x28, 0x99, 0x91, 0x8A}}};  // ambient light
    for (GUID device_class : kClasses) {
        ULONG length = 0;  // 1: only the end of an empty list
        if (CM_Get_Device_Interface_List_SizeW(&length, &device_class, nullptr, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS || length > 1) return true;
    }
    return false;
}

struct Watched {
    LightSensor sensor{nullptr};
    winrt::event_token token;
};
std::unique_ptr<Watched> g_watched;

}  // namespace

bool has_light_sensor() {
#ifdef MONILUX_FAKE_HARDWARE  // test builds: readings are posted by the test
    return true;
#else
    static const bool found = any_sensor_device() && find_sensor() != nullptr;
    return found;
#endif
}

void watch_light(bool watch, HWND window, UINT message) {
    if (watch == (g_watched != nullptr)) return;
    try {
        if (!watch) {
            const auto watched = std::move(g_watched);
            watched->sensor.ReadingChanged(watched->token);
            watched->sensor.ReportInterval(0);
            return;
        }
        auto watched = std::make_unique<Watched>();
        if (!has_light_sensor()) return;
        watched->sensor = find_sensor();
        if (!watched->sensor) return;
        const auto post = [window, message](double lux) {
            PostMessageW(window, message, static_cast<WPARAM>(std::clamp(lux, 0.0, 200'000.0) * 10), 0);
        };
        watched->sensor.ReportInterval(std::max<std::uint32_t>(watched->sensor.MinimumReportInterval(), 2000));
        watched->token = watched->sensor.ReadingChanged([post](const auto&, const auto& changed) { post(changed.Reading().IlluminanceInLux()); });
        if (const auto now = watched->sensor.GetCurrentReading()) post(now.IlluminanceInLux());
        g_watched = std::move(watched);
    } catch (const winrt::hresult_error&) {  // the sensor went away
    }
}

bool has_battery() {
    SYSTEM_POWER_STATUS status{};
    constexpr BYTE kNoBattery = 128, kUnknown = 255;
    return GetSystemPowerStatus(&status) && status.BatteryFlag != kUnknown && !(status.BatteryFlag & kNoBattery);
}

bool on_battery() {
#ifdef MONILUX_FAKE_HARDWARE
    const HANDLE unplugged = OpenEventW(SYNCHRONIZE, FALSE, L"Local\\Monilux.Test.Battery");
    if (unplugged) CloseHandle(unplugged);
    return unplugged != nullptr;
#else
    SYSTEM_POWER_STATUS status{};
    return GetSystemPowerStatus(&status) && status.ACLineStatus == 0;
#endif
}

}  // namespace monilux
