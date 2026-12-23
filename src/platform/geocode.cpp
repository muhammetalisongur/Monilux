#include "platform/geocode.h"

#include <windows.h>
#include <shlwapi.h>
#include <winhttp.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <cwchar>

#include "platform/http.h"

namespace monilux {

SearchResult search_places(const std::wstring& server, const std::wstring& query, const std::wstring& language) {
    wchar_t escaped[1024];
    DWORD length = ARRAYSIZE(escaped);
    if (FAILED(UrlEscapeW(query.c_str(), escaped, &length, URL_ESCAPE_SEGMENT_ONLY | URL_ESCAPE_PERCENT | URL_ESCAPE_AS_UTF8))) {
        return {};
    }
    const auto body = https_get(server, L"/search?format=jsonv2&limit=6&q=" + std::wstring(escaped, length) +
                                            L"&accept-language=" + language);
    if (!body) return {};
    try {
        using winrt::Windows::Data::Json::JsonArray;
        SearchResult result{true, {}};
        for (const auto& value : JsonArray::Parse(winrt::to_hstring(*body))) {
            const auto found = value.GetObject();
            result.places.push_back({std::wstring(found.GetNamedString(L"display_name")),
                                     std::wcstod(found.GetNamedString(L"lat").c_str(), nullptr),
                                     std::wcstod(found.GetNamedString(L"lon").c_str(), nullptr)});
        }
        return result;
    } catch (const winrt::hresult_error&) {
        return {};
    }
}

}  // namespace monilux
