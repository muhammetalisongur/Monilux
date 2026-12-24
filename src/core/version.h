#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace monilux {

// The "tag_name" of a release as the releases service describes it, without a leading "v".
std::optional<std::string> release_version(std::string_view json);
// Both as "1.2.3"; missing parts count as 0. Anything else is not newer.
bool newer_version(std::string_view found, std::string_view current);

}  // namespace monilux
