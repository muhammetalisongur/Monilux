#pragma once

#include <windows.h>

namespace monilux {

// Running from an MSIX package. Windows then keeps much of what is written to the registry to the
// package itself: a Run entry starts nothing and the night light never hears of a change.
bool is_packaged();

// One value of the user's registry, where Windows and every other program see it: written by this
// program, or in a package by reg.exe, which runs outside of it. `size` in bytes; REG_DWORD, REG_SZ or REG_BINARY.
bool write_user_value(const wchar_t* key, const wchar_t* name, unsigned long type, const void* data, unsigned long size);
bool delete_user_value(const wchar_t* key, const wchar_t* name);

// Of a package only. Asks the Store whether it has a newer one; the answer is posted to `window` as
// `message` with 0 none, 1 there is one, 2 not known. False: it could not even be asked.
bool ask_store_update(HWND window, unsigned message);
// Lets the Store bring the one it found. Posts `message` with the percent done, then 101 and 102 as a setup does.
bool install_store_update(HWND window, unsigned message);

// The startup task of the package's manifest, which takes the place of the Run entry.
bool startup_task_enabled();
// False when Windows does not allow it: the user turned it off there, or a policy did.
bool set_startup_task(bool enabled);

}  // namespace monilux
