#pragma once

#include <windows.h>
#include <wrl/client.h>

#include <optional>

struct IWbemServices;
struct IWbemObjectSink;

namespace monilux {

// The built-in panel over WMI (root\wmi). COM must be initialised on the calling thread.
class Panel {
public:
    Panel();
    ~Panel();

    std::optional<int> level();  // nullopt when there is no panel in use
    bool set(int percent);
    // Posts `message` to `window` with the new level whenever the panel changes.
    bool watch(HWND window, UINT message);
    void unwatch();
    void disconnect();

private:
    bool connect();
    Microsoft::WRL::ComPtr<IWbemServices> services_;
    Microsoft::WRL::ComPtr<IWbemObjectSink> sink_;
};

}  // namespace monilux
