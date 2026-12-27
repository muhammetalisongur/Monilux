#include "platform/links.h"

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.System.h>

namespace monilux {

void open_link(const wchar_t* address) {
    try {
        winrt::Windows::System::Launcher::LaunchUriAsync(winrt::Windows::Foundation::Uri(address));
    } catch (const winrt::hresult_error&) {  // nothing opens this kind of address here
    }
}

}  // namespace monilux
