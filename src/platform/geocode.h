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

// Cities and neighbourhoods matching what was typed so far, from a Photon server (made
// for search-as-you-type; keep requests few). Blocks: not on the UI thread.
SearchResult search_places(const std::wstring& server, const std::wstring& query, const std::wstring& language);

}  // namespace monilux
