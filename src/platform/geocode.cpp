#include "platform/geocode.h"

#include <windows.h>
#include <shlwapi.h>
#include <winhttp.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <algorithm>

#include "platform/http.h"

namespace monilux {

SearchResult search_places(const std::wstring& server, const std::wstring& query, const std::wstring& language) {
    wchar_t escaped[1024];
    DWORD length = ARRAYSIZE(escaped);
    if (FAILED(UrlEscapeW(query.c_str(), escaped, &length, URL_ESCAPE_SEGMENT_ONLY | URL_ESCAPE_PERCENT | URL_ESCAPE_AS_UTF8))) {
        return {};
    }
    std::wstring path = L"/api/?limit=6&layer=city&layer=district&layer=locality&layer=county&q=" + std::wstring(escaped, length);
    // The public server knows these names only; anything else is refused. Without it, local names.
    for (const wchar_t* known : {L"en", L"de", L"fr"}) {
        if (language == known) path += L"&lang=" + language;
    }
    const auto body = https_get(server, path);
    if (!body) return {};
    try {
        using winrt::Windows::Data::Json::JsonObject;
        SearchResult result{true, {}};
        for (const auto& value : JsonObject::Parse(winrt::to_hstring(*body)).GetNamedArray(L"features")) {
            const auto feature = value.GetObject();
            const auto properties = feature.GetNamedObject(L"properties");
            const auto point = feature.GetNamedObject(L"geometry").GetNamedArray(L"coordinates");
            // "Moda, Kadıköy, İstanbul, Türkiye": each level once.
            std::wstring name, last;
            for (const wchar_t* key : {L"name", L"district", L"city", L"state", L"country"}) {
                const std::wstring part(properties.GetNamedString(key, L""));
                if (part.empty() || part == last) continue;
                name += (name.empty() ? L"" : L", ") + part;
                last = part;
            }
            const bool listed = std::ranges::any_of(result.places, [&](const Place& place) { return place.name == name; });
            if (!name.empty() && !listed) result.places.push_back({name, point.GetNumberAt(1), point.GetNumberAt(0)});
        }
        return result;
    } catch (const winrt::hresult_error&) {
        return {};
    }
}

}  // namespace monilux
