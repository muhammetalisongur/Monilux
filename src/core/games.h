#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace monilux {

// Whether a program is a game, by its full path: one that Windows has recorded as such, or one that
// lies where the game stores install theirs. Case does not matter.
bool game_path(std::wstring_view path, const std::vector<std::wstring>& recorded);

}  // namespace monilux
