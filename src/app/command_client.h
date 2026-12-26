#pragma once

#include <windows.h>

namespace monilux {

inline constexpr wchar_t kMainClass[] = L"Monilux.Main";
inline constexpr ULONG_PTR kCommandData = 0x4D4C5558;  // of the WM_COPYDATA that carries a command
inline constexpr DWORD kMostCommandBytes = 4096;

// Started with arguments: hands them to the running Monilux, prints the answer and returns
// the exit code.
int run_command_line(int count, wchar_t** arguments);

}  // namespace monilux
