#include "core/version.h"

#include <array>

namespace monilux {
namespace {

std::optional<std::array<int, 3>> parts(std::string_view text) {
    std::array<int, 3> result{};
    std::size_t part = 0, digits = 0;
    for (const char c : text) {
        if (c >= '0' && c <= '9' && ++digits <= 6) {
            result[part] = result[part] * 10 + (c - '0');
        } else if (c == '.' && digits > 0 && part < 2) {
            ++part;
            digits = 0;
        } else {
            return std::nullopt;
        }
    }
    if (digits == 0) return std::nullopt;
    return result;
}

}  // namespace

std::optional<std::string> release_version(std::string_view json) {
    constexpr std::string_view key = "\"tag_name\"";
    auto at = json.find(key);
    if (at == std::string_view::npos) return std::nullopt;
    at = json.find_first_not_of(" \t\r\n:", at + key.size());
    if (at == std::string_view::npos || json[at] != '"') return std::nullopt;
    const auto end = json.find('"', ++at);
    if (end == std::string_view::npos) return std::nullopt;
    std::string_view tag = json.substr(at, end - at);
    if (!tag.empty() && tag.front() == 'v') tag.remove_prefix(1);
    if (!parts(tag)) return std::nullopt;
    return std::string(tag);
}

std::optional<std::string> release_sha256(std::string_view json, std::string_view file) {
    const auto name = json.find("\"" + std::string(file) + "\"");
    if (name == std::string_view::npos) return std::nullopt;
    // The address of the file closes its description; what follows belongs to the next one.
    const auto end = json.find("\"browser_download_url\"", name);
    constexpr std::string_view key = "\"sha256:";
    const auto at = json.find(key, name);
    if (at == std::string_view::npos || at > end || json.size() < at + key.size() + 65) return std::nullopt;
    const std::string_view digits = json.substr(at + key.size(), 64);
    if (digits.find_first_not_of("0123456789abcdef") != std::string_view::npos || json[at + key.size() + 64] != '"') return std::nullopt;
    return std::string(digits);
}

bool newer_version(std::string_view found, std::string_view current) {
    const auto a = parts(found), b = parts(current);
    return a && b && *a > *b;
}

}  // namespace monilux
