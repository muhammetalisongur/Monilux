#pragma once

#include <string>
#include <vector>

namespace monilux {

struct Place {
    std::wstring name;
    double latitude = 0;
    double longitude = 0;
};

struct SearchResult {
    bool ok = false;
    std::vector<Place> places;
};

// One search on a Nominatim server, on the user's request only (its usage policy forbids
// searching while typing). Blocks: not on the UI thread.
SearchResult search_places(const std::wstring& server, const std::wstring& query, const std::wstring& language);

}  // namespace monilux
