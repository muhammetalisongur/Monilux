#include "core/percent.h"
#include "app/language.h"

#include <ctime>
#include <algorithm>
#include <cctype>

#include "core/i18n.h"
#include "platform/system.h"

namespace monilux {
namespace {

constexpr wchar_t kType[] = L"LANGFILE";
Catalog g_catalog;
std::string g_current = "en";

std::string_view resource_text(const std::string& tag) {
    const HRSRC found = FindResourceW(nullptr, widen(tag).c_str(), kType);
    if (!found) return {};
    const HGLOBAL data = LoadResource(nullptr, found);
    return {static_cast<const char*>(LockResource(data)), SizeofResource(nullptr, found)};
}

// Resource names come back in upper case: "PT-BR" -> "pt-BR", "ZH-HANS" -> "zh-Hans".
std::string canonical(std::string tag) {
    const auto dash = tag.find('-');
    for (std::size_t i = 0; i < tag.size(); ++i) {
        const bool region = dash != std::string::npos && i > dash && tag.size() - dash - 1 == 2;
        const bool script_start = dash != std::string::npos && i == dash + 1 && tag.size() - dash - 1 == 4;
        tag[i] = static_cast<char>(region || script_start ? std::toupper(static_cast<unsigned char>(tag[i]))
                                                          : std::tolower(static_cast<unsigned char>(tag[i])));
    }
    return tag;
}

BOOL CALLBACK collect(HMODULE, LPCWSTR, LPWSTR name, LONG_PTR list) {
    if (!IS_INTRESOURCE(name)) reinterpret_cast<std::vector<std::string>*>(list)->push_back(canonical(narrow(name)));
    return TRUE;
}

std::string windows_language() {
    wchar_t name[LOCALE_NAME_MAX_LENGTH]{};
    ULONG count = 0, size = 0;
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &size) && size) {
        std::wstring buffer(size, L'\0');
        if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, buffer.data(), &size)) return narrow(buffer.c_str());
    }
    return GetUserDefaultLocaleName(name, ARRAYSIZE(name)) ? narrow(name) : "en";
}

}  // namespace

std::wstring widen(const std::string& utf8) {
    const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring result(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), result.data(), size);
    return result;
}

std::string narrow(const std::wstring& text) {
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size, nullptr, nullptr);
    return result;
}

const std::vector<Language>& languages() {
    static const std::vector<Language> list = [] {
        std::vector<std::string> tags;
        EnumResourceNamesW(nullptr, kType, collect, reinterpret_cast<LONG_PTR>(&tags));
        std::ranges::sort(tags);
        std::vector<Language> result;
        for (const auto& tag : tags) {
            const auto strings = parse_catalog(resource_text(tag));
            result.push_back({tag, strings && strings->contains("language_name") ? widen(strings->at("language_name")) : widen(tag)});
        }
        return result;
    }();
    return list;
}

std::string language_for(const std::string& setting) {
    std::vector<std::string> tags;
    for (const auto& language : languages()) tags.push_back(language.tag);
    return std::ranges::find(tags, setting) != tags.end() ? setting : match_language(windows_language(), tags);
}

void load_language(const std::string& setting) {
    g_current = language_for(setting);
    g_catalog.load(resource_text("en"), resource_text(g_current));
    set_percent_sign_first(g_current == "tr");
}

std::wstring tr(const char* key) { return widen(g_catalog.get(key)); }

std::wstring clock_of(std::int64_t when) {
    const std::time_t time = when;
    std::tm local{};
    return localtime_s(&local, &time) == 0 ? clock_text(local.tm_hour * 60 + local.tm_min) : L"";
}

std::wstring duration_text(int minutes) {
    const bool hours = minutes >= 60 && minutes % 60 == 0;
    return std::to_wstring(hours ? minutes / 60 : minutes) + L" " + tr(hours ? "hours_short" : "minutes_short");
}

bool rtl_language() { return g_current == "ar"; }
std::string current_language() { return g_current; }

}  // namespace monilux
