#pragma once

#include <string>
#include <vector>

#include "core/key_binding.h"

namespace monilux {

std::wstring binding_name(const KeyBinding& binding);
std::vector<std::wstring> binding_parts(const KeyBinding& binding);  // key by key; without a key only the modifiers

}  // namespace monilux
