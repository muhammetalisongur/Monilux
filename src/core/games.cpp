#include "core/games.h"

#include <algorithm>

namespace monilux {
namespace {

std::wstring lower(std::wstring_view text) {
    std::wstring result(text);
    for (wchar_t& c : result) {
        if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
        if (c == L'/') c = L'\\';
    }
    return result;
}

}  // namespace

bool game_path(std::wstring_view path, const std::vector<std::wstring>& recorded) {
    const std::wstring wanted = lower(path);
    if (wanted.empty()) return false;
    if (std::any_of(recorded.begin(), recorded.end(), [&](const auto& known) { return lower(known) == wanted; })) return true;
    // The stores' own programs lie beside these folders, not in them.
    constexpr std::wstring_view kFolders[] = {L"\\steamapps\\common\\", L"\\xboxgames\\", L"\\gog galaxy\\games\\", L"\\gog games\\",
                                              L"\\ubisoft game launcher\\games\\", L"\\ea games\\"};
    if (std::any_of(std::begin(kFolders), std::end(kFolders), [&](auto folder) { return wanted.find(folder) != std::wstring::npos; })) return true;
    const std::size_t epic = wanted.find(L"\\epic games\\");
    return epic != std::wstring::npos && wanted.find(L"\\epic games\\launcher\\") == std::wstring::npos &&
           wanted.find(L"\\epic games\\epic online services\\") == std::wstring::npos;
}

}  // namespace monilux
