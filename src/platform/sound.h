#pragma once

#include <guiddef.h>

#include <map>
#include <string>
#include <vector>

namespace monilux {

struct SoundOutput {
    std::wstring id;       // of the Windows sound output
    bool current = false;  // the computer plays through it
    int volume = 100;      // percent in Windows, 0 when muted there; the monitor has its own besides
};

// The sound outputs of monitors, by the id of the display. Windows gives a monitor and its sound the
// same container, so two monitors of one model are told apart. The thread needs COM.
std::map<std::wstring, SoundOutput> sound_outputs(const std::vector<std::wstring>& displays);
// Makes it the output of the computer. Calls follow only if they went the same way as the rest.
bool play_through(const std::wstring& output);
// Its volume in Windows; anything above 0 ends a mute. Notifications of it carry kOwnVolumeChange.
void set_output_volume(const std::wstring& output, int percent);
inline constexpr GUID kOwnVolumeChange = {0x5d1f6b0e, 0x3c57, 0x4b1a, {0x9e, 0x42, 0x71, 0xd8, 0x0c, 0x6a, 0x25, 0xf3}};

}  // namespace monilux
