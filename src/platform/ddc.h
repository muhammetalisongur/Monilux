#pragma once

#include <windows.h>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "platform/displays.h"

namespace monilux {

struct VcpValue {
    std::uint32_t current = 0;
    std::uint32_t maximum = 0;
};

// DDC/CI handles of the external monitors, keyed by display id. Calls block for tens of
// milliseconds: use from the monitor thread only.
class Ddc {
public:
    Ddc() = default;
    Ddc(const Ddc&) = delete;
    Ddc& operator=(const Ddc&) = delete;
    ~Ddc() { close(); }

    void open(const std::vector<Display>& displays);
    void close();

    // The monitor's own list of what it supports. Takes a second or two.
    std::string capabilities(const std::wstring& id) const;
    std::optional<VcpValue> get(const std::wstring& id, std::uint8_t code) const;
    bool set(const std::wstring& id, std::uint8_t code, std::uint32_t value) const;

private:
    std::map<std::wstring, HANDLE> monitors_;
};

}  // namespace monilux
