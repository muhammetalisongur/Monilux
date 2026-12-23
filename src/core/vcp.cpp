#include "core/vcp.h"

#include <algorithm>
#include <cctype>

namespace monilux {
namespace {

int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Start of the body of "vcp(", or npos.
std::size_t find_vcp(std::string_view text) {
    for (std::size_t i = 0; i + 4 <= text.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(text[i])) == 'v' &&
            std::tolower(static_cast<unsigned char>(text[i + 1])) == 'c' &&
            std::tolower(static_cast<unsigned char>(text[i + 2])) == 'p' && text[i + 3] == '(') {
            return i + 4;
        }
    }
    return std::string_view::npos;
}

}  // namespace

std::optional<Capabilities> parse_capabilities(std::string_view text) {
    std::size_t i = find_vcp(text);
    if (i == std::string_view::npos) return std::nullopt;

    Capabilities result;
    int depth = 0;
    std::uint8_t code = 0;
    while (i < text.size()) {
        const char c = text[i];
        if (c == '(') {
            ++depth;
            ++i;
        } else if (c == ')') {
            if (depth == 0) return result;
            --depth;
            ++i;
        } else if (hex(c) >= 0 && i + 1 < text.size() && hex(text[i + 1]) >= 0) {
            const auto value = static_cast<std::uint8_t>(hex(c) * 16 + hex(text[i + 1]));
            if (depth == 0) {
                code = value;
                result.codes.insert(value);
            } else if (depth == 1 && code == vcp::kInput) {
                result.inputs.push_back(value);
            }
            i += 2;
        } else {
            ++i;
        }
    }
    return std::nullopt;  // the group never closed
}

int to_percent(std::uint32_t value, std::uint32_t maximum) {
    if (maximum == 0) return 0;
    const std::uint64_t clamped = std::min(value, maximum);
    return static_cast<int>((clamped * 100 + maximum / 2) / maximum);
}

std::uint32_t from_percent(int percent, std::uint32_t maximum) {
    const std::uint64_t clamped = static_cast<std::uint64_t>(std::clamp(percent, 0, 100));
    return static_cast<std::uint32_t>((clamped * maximum + 50) / 100);
}

}  // namespace monilux
