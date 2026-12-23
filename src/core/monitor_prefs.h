#pragma once

#include <cstdint>
#include <string>

namespace monilux {

// The user may narrow the part of the hardware range that 0 .. 100 % stands for.
struct LevelRange {
    int low = 0;
    int high = 100;
};
LevelRange make_range(int low, int high);  // ordered, inside 0..100, at least 10 apart
int to_hardware(int percent, const LevelRange& range);
int from_hardware(int level, const LevelRange& range);

// Name of an input source value (VCP 0x60).
std::wstring input_name(std::uint8_t code);

}  // namespace monilux
