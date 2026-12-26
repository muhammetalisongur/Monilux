#pragma once

#include <windows.h>

#include <map>
#include <string>

namespace monilux {

// Puts the layers, if there are any, above a window of Monilux that has just gone on top.
void raise_shades();

// A black see-through layer over a monitor's picture. The windows, and the hook that keeps them
// on top, exist only while a monitor is darkened. UI thread only.
class Shades {
public:
    Shades() = default;
    Shades(const Shades&) = delete;
    Shades& operator=(const Shades&) = delete;
    ~Shades() { clear(); }

    static constexpr int kBlack = 101;  // nothing shines through

    // Monitor id to shade, 0 .. 100 or kBlack. Monitors that show the same picture share the darkest one.
    void set(const std::map<std::wstring, int>& shades);
    void displays_changed();  // sizes and places are looked up again
    void clear();

private:
    void place();

    std::map<std::wstring, int> wanted_;     // only those above 0
    std::map<std::wstring, HWND> windows_;   // by the desktop picture they cover
    std::map<std::wstring, std::wstring> pictures_;  // monitor id to desktop picture
};

}  // namespace monilux
