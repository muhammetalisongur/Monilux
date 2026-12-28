#pragma once

#include <windows.h>

#include <filesystem>
#include <string>
#include <string_view>

namespace monilux {

// The setup program put this copy here, so it can also replace it.
bool installed_by_setup();
// Where the setup program of a newer version is kept until it has run.
std::filesystem::path setup_file();
// The contents have this SHA-256, given in hexadecimal digits.
bool has_sha256(std::string_view contents, std::string_view digits);
// Starts it, in the given language ("tr"), to replace this program and start the new one. The process, for the caller to close.
// The Store build has none of this: Windows brings its updates.
HANDLE start_setup(const std::filesystem::path& setup, const std::wstring& language);

}  // namespace monilux
