#pragma once

#include <windows.h>

#include <thread>

namespace monilux {

// While it exists, what the computer plays through one monitor is played by the other monitors with
// a sound output too. Nothing happens while the output is no monitor: headphones stay private.
// It sleeps while nothing plays, and follows Windows when the output or the monitors change.
class SoundShare {
public:
    SoundShare();
    ~SoundShare();
    SoundShare(const SoundShare&) = delete;
    SoundShare& operator=(const SoundShare&) = delete;

private:
    void run();
    HANDLE stop_ = nullptr, change_ = nullptr;
    std::thread thread_;
};

}  // namespace monilux
