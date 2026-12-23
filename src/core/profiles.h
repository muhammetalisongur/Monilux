#pragma once

#include <string>
#include <vector>

#include "core/settings.h"

namespace monilux {

// The named sets the user can switch to. A new installation has three empty ones.
std::vector<int> profile_ids(const Settings& settings);
std::string profile_section(int id);
int add_profile(Settings& settings);  // the new id; ids are never used twice
void remove_profile(Settings& settings, int id);

}  // namespace monilux
