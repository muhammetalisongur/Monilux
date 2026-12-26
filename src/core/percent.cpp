#include "core/percent.h"

namespace monilux {
namespace {
bool g_sign_first = false;
}  // namespace

std::wstring percent_text(int percent) {
    const std::wstring number = std::to_wstring(percent);
    return g_sign_first ? L"%" + number : number + L"%";
}

void set_percent_sign_first(bool first) { g_sign_first = first; }

}  // namespace monilux
