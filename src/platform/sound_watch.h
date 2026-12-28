#pragma once

#include <windows.h>

#include <memory>

namespace monilux {

// While it exists, `message` is posted to `window` when the sound outputs change (WPARAM 1: this has
// to be made anew to hear about the new ones) or the volume of one in Windows does (0).
// The program's own changes of volume are not told.
class SoundWatch {
public:
    SoundWatch(HWND window, UINT message);
    ~SoundWatch();

private:
    struct Parts;
    std::unique_ptr<Parts> parts_;
};

}  // namespace monilux
