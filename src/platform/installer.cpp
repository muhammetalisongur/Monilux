#include "platform/installer.h"

#include <bcrypt.h>

namespace monilux {

bool installed_by_setup() {
#ifdef MONILUX_STORE
    return false;
#else
    wchar_t path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!length || length == ARRAYSIZE(path)) return false;
    std::error_code error;
    return std::filesystem::exists(std::filesystem::path(path).parent_path() / L"uninstall.exe", error);
#endif
}

std::filesystem::path setup_file() {
    std::error_code error;
    const auto folder = std::filesystem::temp_directory_path(error);
    return error ? std::filesystem::path() : folder / L"Monilux-update-setup.exe";
}

bool has_sha256(std::string_view contents, std::string_view digits) {
    unsigned char hash[32];
    if (digits.size() != 2 * sizeof(hash) ||
        BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(contents.data())),
                   static_cast<ULONG>(contents.size()), hash, sizeof(hash)) != 0) {
        return false;
    }
    constexpr char kDigits[] = "0123456789abcdef";
    for (std::size_t i = 0; i < sizeof(hash); ++i) {
        if (digits[2 * i] != kDigits[hash[i] >> 4] || digits[2 * i + 1] != kDigits[hash[i] & 15]) return false;
    }
    return true;
}

HANDLE start_setup([[maybe_unused]] const std::filesystem::path& setup, [[maybe_unused]] const std::wstring& language) {
#ifdef MONILUX_STORE
    return nullptr;
#else
    std::wstring command = L"\"" + setup.wstring() + L"\" /UPDATE";
    wchar_t locale[LOCALE_NAME_MAX_LENGTH];  // "tr" becomes "tr-TR", which has a number
    if (ResolveLocaleName(language.c_str(), locale, ARRAYSIZE(locale))) {
        if (const LCID number = LocaleNameToLCID(locale, 0)) command += L" /LANG=" + std::to_wstring(number);
    }
    STARTUPINFOW start{sizeof(start)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(setup.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process)) return nullptr;
    CloseHandle(process.hThread);
    return process.hProcess;
#endif
}

}  // namespace monilux
