#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace monilux {

// Windows has no night light API; it keeps the state in a registry blob (Bond compact
// binary). Both functions return nothing unless every part of the blob is exactly what
// this code knows, so an unknown layout is never written to.
std::optional<bool> night_light_on(std::span<const std::uint8_t> blob);
// What Windows itself writes when the switch is used: `unix_seconds` goes into the outer
// record, `file_time` (100 ns since 1601) into the state as the time of the change.
std::optional<std::vector<std::uint8_t>> with_night_light(std::span<const std::uint8_t> blob, bool on,
                                                          std::uint64_t unix_seconds, std::uint64_t file_time);

}  // namespace monilux
