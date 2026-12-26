#pragma once

#include <cstdint>

#include "core/sun.h"

namespace monilux {

// A preset is applied once per period, so a manual change stays until the next one.
bool preset_due(std::int64_t since, std::int64_t applied_since, bool locked);

// Preset level used when the settings have none.
int default_level(Period period);
const char* period_key(Period period);  // name in the settings file

// A change that is spread over minutes. The clock alone says where it is, so sleep does not delay it.
int glide_level(int from, int to, std::int64_t start, std::int64_t end, std::int64_t now);
// Seconds until the next step is worth taking.
std::int64_t glide_wait(int from, int to, std::int64_t start, std::int64_t end, std::int64_t now);

}  // namespace monilux
