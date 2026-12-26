#pragma once

#include <string>

namespace monilux {

// "30%", or "%30" in the languages that write the sign first.
std::wstring percent_text(int percent);
// Chosen once with the language.
void set_percent_sign_first(bool first);

}  // namespace monilux
