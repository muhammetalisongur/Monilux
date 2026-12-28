#pragma once

#include <windows.h>
#include <ole2.h>  // left out by WIN32_LEAN_AND_MEAN
#include <uiautomation.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace monilux {

// One control of a custom drawn window, as a screen reader meets it.
struct AccessNode {
    std::wstring id;    // stable while the control exists
    std::wstring name;
    CONTROLTYPEID type = UIA_TextControlTypeId;
    RECT rect{};        // client pixels
    std::wstring value; // of a field or a list
    std::optional<bool> toggled, selected;
    std::optional<int> range;  // 0 .. 100
    bool invokable = false, focused = false;
    bool enabled = true;
};

struct AccessSource {
    std::function<std::vector<AccessNode>()> nodes;
    std::function<void(const std::wstring& id)> invoke;  // press, toggle or choose
    std::function<void(const std::wstring& id, int value)> set_range;
    std::function<void(const std::wstring& id, const std::wstring& value)> set_value;
};

// UI Automation for one window. Nothing is built until a screen reader or a test tool asks.
class Accessibility {
public:
    Accessibility() = default;
    Accessibility(const Accessibility&) = delete;
    Accessibility& operator=(const Accessibility&) = delete;
    ~Accessibility() { detach(); }

    // The answer to WM_GETOBJECT; nullopt when the message asks for something else.
    std::optional<LRESULT> answer(HWND window, WPARAM wparam, LPARAM lparam, const std::wstring& name, AccessSource source);
    void detach();  // the window is going away

    struct State;

private:
    std::shared_ptr<State> state_;
};

}  // namespace monilux
