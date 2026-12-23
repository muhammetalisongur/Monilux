#pragma once

#include <string>
#include <vector>

namespace monilux {

// One label per name, in the same order. Equal names get " (1)", " (2)" ... by
// desktop position, left to right.
std::vector<std::wstring> monitor_labels(const std::vector<std::wstring>& names,
                                         const std::vector<int>& left_edges);

}  // namespace monilux
