#include "platform/location.h"

#include <winrt/Windows.Devices.Geolocation.h>
#include <winrt/Windows.Foundation.h>

namespace monilux {

void ask_location_access(HWND window, UINT message) {
    using winrt::Windows::Devices::Geolocation::GeolocationAccessStatus;
    using winrt::Windows::Devices::Geolocation::Geolocator;
    using winrt::Windows::Foundation::AsyncStatus;
    try {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
    } catch (const winrt::hresult_error&) {  // the thread already has one
    }
    try {
        Geolocator::RequestAccessAsync().Completed([window, message](const auto& operation, AsyncStatus status) {
            const bool allowed = status == AsyncStatus::Completed && operation.GetResults() == GeolocationAccessStatus::Allowed;
            PostMessageW(window, message, allowed, 0);
        });
    } catch (const winrt::hresult_error&) {
        PostMessageW(window, message, 0, 0);
    }
}

std::optional<Position> read_windows_location() {
    using winrt::Windows::Devices::Geolocation::Geolocator;
    try {
        winrt::init_apartment();
        const auto found = Geolocator().GetGeopositionAsync().get();
        const auto point = found.Coordinate().Point().Position();
        return Position{point.Latitude, point.Longitude};
    } catch (const winrt::hresult_error&) {
        return std::nullopt;
    }
}

}  // namespace monilux
