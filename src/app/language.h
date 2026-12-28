#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace monilux {

struct Language {
    std::string tag;    // "tr", "pt-BR"
    std::wstring name;  // as written in its own file
};

const std::vector<Language>& languages();
// `setting` is a tag, or empty to follow the Windows display language.
std::string language_for(const std::string& setting);  // the one that `setting` leads to here
void load_language(const std::string& setting);
std::wstring clock_of(std::int64_t when);  // the same for a Unix time
std::wstring duration_text(int minutes);  // "30 min", "6 h"
std::wstring tr(const char* key);
bool rtl_language();
std::string current_language();

std::wstring widen(const std::string& utf8);
std::string narrow(const std::wstring& text);

}  // namespace monilux
