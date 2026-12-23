#pragma once

#include <cstdint>

#include "core/sun.h"

namespace monilux {

// A preset is applied once per period, so a manual change stays until the next one.
bool preset_due(const SunState& state, std::int64_t applied_since, bool enabled, bool locked);

// Preset level used when the settings have none.
int default_level(Period period);
const char* period_key(Period period);  // name in the settings file

}  // namespace monilux
