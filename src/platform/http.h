#pragma once

#include <functional>
#include <optional>
#include <string>

namespace monilux {

// GET https://host/path. The body, or nothing unless the answer is 200 and within the limit.
// Progress is told in percent when the length is known; answering false gives up.
std::optional<std::string> https_get(const std::wstring& host, const std::wstring& path, std::size_t limit = 1024 * 1024,
                                     const std::function<bool(int)>& progress = {});

}  // namespace monilux
