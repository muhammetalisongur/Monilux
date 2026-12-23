#pragma once

#include <optional>
#include <string>

namespace monilux {

// GET https://host/path. The body, or nothing unless the answer is 200 and at most 1 MB.
std::optional<std::string> https_get(const std::wstring& host, const std::wstring& path);

}  // namespace monilux
