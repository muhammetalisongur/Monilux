#pragma once

#include <windows.h>

namespace monilux {

bool has_light_sensor();  // asked once, the answer is kept
// While watched, `message` arrives with the light in tenths of a lux as WPARAM. The sensor
// reports changes itself; nothing is polled.
void watch_light(bool watch, HWND window, UINT message);

bool has_battery();
bool on_battery();

}  // namespace monilux
