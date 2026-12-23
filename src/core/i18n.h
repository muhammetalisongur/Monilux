#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace monilux {

// key=value lines in UTF-8; a missing key falls back to English.
class Catalog {
public:
    bool load(std::string_view english, std::string_view chosen);  // false: a file is malformed
    std::string get(std::string_view key) const;                   // the key itself if unknown

private:
    std::map<std::string, std::string, std::less<>> strings_;
};

std::optional<std::map<std::string, std::string, std::less<>>> parse_catalog(std::string_view text);

// The available language that suits a Windows language tag such as "pt-PT" or "zh-CN".
std::string match_language(std::string_view windows_tag, const std::vector<std::string>& available);

}  // namespace monilux
