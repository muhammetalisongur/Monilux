#include "core/reg_line.h"

namespace monilux {
namespace {

// As the program reads its arguments: a quote, and the backslashes before one or before the end, are doubled up.
std::wstring quoted(std::wstring_view text) {
    std::wstring out = L"\"";
    std::size_t slashes = 0;
    for (const wchar_t letter : text) {
        if (letter == L'"') out.append(slashes + 1, L'\\');
        slashes = letter == L'\\' ? slashes + 1 : 0;
        out += letter;
    }
    out.append(slashes, L'\\');
    return out + L"\"";
}

std::wstring place(std::wstring_view key, const wchar_t* name) {
    return quoted(L"HKCU\\" + std::wstring(key)) + (name && *name ? L" /v " + quoted(name) : L" /ve");
}

}  // namespace

std::wstring reg_add_line(std::wstring_view key, const wchar_t* name, std::wstring_view type, std::wstring_view data) {
    return L"add " + place(key, name) + L" /t " + std::wstring(type) + L" /d " + quoted(data) + L" /f";
}

std::wstring reg_delete_line(std::wstring_view key, const wchar_t* name) { return L"delete " + place(key, name) + L" /f"; }

std::wstring hex_digits(std::span<const std::uint8_t> bytes) {
    std::wstring digits;
    for (const std::uint8_t byte : bytes) {
        digits += L"0123456789ABCDEF"[byte >> 4];
        digits += L"0123456789ABCDEF"[byte & 15];
    }
    return digits;
}

}  // namespace monilux
