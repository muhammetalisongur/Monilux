#pragma once

#include <map>
#include <string>

namespace monilux {

// Shows every monitor its own name in large letters for a moment. `names`: monitor id to name;
// monitors that show the same picture share one sign.
void identify_monitors(const std::map<std::wstring, std::wstring>& names);

}  // namespace monilux
