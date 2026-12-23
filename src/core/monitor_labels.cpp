#include "core/monitor_labels.h"

#include <algorithm>

namespace monilux {

std::vector<std::wstring> monitor_labels(const std::vector<std::wstring>& names,
                                         const std::vector<int>& left_edges) {
    std::vector<std::wstring> labels = names;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (std::ranges::count(names, names[i]) < 2) continue;
        int position = 1;
        for (std::size_t j = 0; j < names.size(); ++j) {
            const bool before = left_edges[j] < left_edges[i] || (left_edges[j] == left_edges[i] && j < i);
            if (j != i && names[j] == names[i] && before) ++position;
        }
        labels[i] += L" (" + std::to_wstring(position) + L")";
    }
    return labels;
}

}  // namespace monilux
