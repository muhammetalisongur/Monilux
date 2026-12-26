#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace monilux {

// File name of the program a window belongs to, empty when it cannot be asked.
std::wstring program_of(HWND window);
// Whether it is a game: by its place, by what Windows has recorded, or because it owns the screen.
bool game_of(HWND window);
// The programs that have a window on the desktop now, sorted, each once; our own left out.
std::vector<std::wstring> open_programs();

// Posts `message` to `window`, with the new foreground window in WPARAM, while `watch` is on.
// Windows reports the change itself: nothing is asked in between.
// With `moves` also when a window has been dragged somewhere else.
void watch_foreground(bool watch, HWND window, UINT message, bool moves = false);

// Posts message with a zero WPARAM once, when the program of of ends: Windows does not
// always report a new foreground window then. A null of stops waiting.
void watch_exit(HWND of, HWND window, UINT message);

// The top windows on the desktop, for finding a program that already runs.
std::vector<HWND> open_windows();
// The same for any number of programs: message carries the process id in WPARAM when one ends.
// Until forget_running() for that id it counts as running. False when it cannot be watched.
bool watch_running(HWND of, HWND window, UINT message);
void forget_running(DWORD process);
void forget_all_running();
std::vector<std::wstring> running_programs();  // those being watched, each once

}  // namespace monilux
