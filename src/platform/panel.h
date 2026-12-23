#pragma once

#include <wrl/client.h>

#include <optional>

struct IWbemServices;

namespace monilux {

// The built-in panel over WMI (root\wmi). COM must be initialised on the calling thread.
class Panel {
public:
    Panel();
    ~Panel();

    std::optional<int> level();  // nullopt when there is no panel in use
    bool set(int percent);
    void disconnect();

private:
    bool connect();
    Microsoft::WRL::ComPtr<IWbemServices> services_;
};

}  // namespace monilux
