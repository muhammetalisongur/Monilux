#pragma once

#include <windows.h>

#include <optional>
#include <string>

namespace monilux {

// The file dialogs of Windows, over `owner`; the kind of file is that of `name`. Empty when the user changed their mind.
std::wstring ask_file_to_save(HWND owner, const std::wstring& name);
std::wstring ask_file_to_open(HWND owner);

std::optional<std::string> read_small_file(const std::wstring& path);  // up to 1 MB
bool write_file(const std::wstring& path, const std::string& text);

}  // namespace monilux
