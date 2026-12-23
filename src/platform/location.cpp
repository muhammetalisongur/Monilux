#include "platform/location.h"

#include <winrt/Windows.Devices.Geolocation.h>
#include <winrt/Windows.Foundation.h>

namespace monilux {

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
