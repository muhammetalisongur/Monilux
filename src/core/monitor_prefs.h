#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace monilux {

// The user may narrow the part of the hardware range that 0 .. 100 % stands for.
struct LevelRange {
    int low = 0;
    int high = 100;
};
LevelRange make_range(int low, int high);  // ordered, inside 0..100, at least 10 apart
int to_hardware(int percent, const LevelRange& range);
int from_hardware(int level, const LevelRange& range);

// The model part of a display id: monitors of one model have the same factory values.
std::string monitor_model(std::string_view id);

// Name of an input source value (VCP 0x60).
std::wstring input_name(std::uint8_t code);
bool has_input_name(std::uint8_t code);  // else only its number is known
// The inputs worth offering at a glance: those with a name, theirs or the user's (`own`),
// and only where there is a choice.
std::vector<std::uint8_t> named_inputs(const std::vector<std::uint8_t>& inputs, const std::vector<std::uint8_t>& own = {});

}  // namespace monilux
