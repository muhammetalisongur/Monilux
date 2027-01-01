#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace monilux {

// What reg.exe is given to write or remove one value of the user's registry. A Store package
// leaves such a write to a program outside it: its own would stay inside the package.
// No name: the unnamed value of the key.
std::wstring reg_add_line(std::wstring_view key, const wchar_t* name, std::wstring_view type, std::wstring_view data);
std::wstring reg_delete_line(std::wstring_view key, const wchar_t* name);
std::wstring hex_digits(std::span<const std::uint8_t> bytes);

}  // namespace monilux
