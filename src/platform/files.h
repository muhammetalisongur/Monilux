#pragma once

#include <windows.h>

#include <optional>
#include <string>

namespace monilux {

// Settings are kept, so they start in Documents; diagnostics are sent once and thrown away, so on the
// desktop. After that each opens where it was used last, whatever the other dialogs were used for.
enum class FileUse { settings, diagnostics };

// The file dialogs of Windows, over `owner`. Empty when the user changed their mind.
std::wstring ask_file_to_save(HWND owner, FileUse use, const std::wstring& name);
std::wstring ask_file_to_open(HWND owner, FileUse use);

// The installed applications, shown by Windows with their names and pictures; a program that is not
// among them can be found by its file in the same window. The file is empty when it has none.
struct PickedProgram {
    std::wstring file, path, name;
};
std::optional<PickedProgram> ask_program(HWND owner, const std::wstring& words);  // on its title and its button

std::optional<std::string> read_small_file(const std::wstring& path);  // up to 1 MB
bool write_file(const std::wstring& path, const std::string& text);

}  // namespace monilux
