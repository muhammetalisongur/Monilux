#include "platform/http.h"

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <memory>

namespace monilux {
namespace {

struct Close {
    void operator()(void* handle) const { WinHttpCloseHandle(handle); }
};
using Handle = std::unique_ptr<void, Close>;

}  // namespace

std::optional<std::string> https_get(const std::wstring& host, const std::wstring& path, std::size_t limit,
                                     const std::function<bool(int)>& progress) {
    const Handle session(WinHttpOpen(L"Monilux/" MONILUX_VERSION_W L" (Windows tray application)",
                                     WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0));
    if (!session) return std::nullopt;
    WinHttpSetTimeouts(session.get(), 10000, 10000, 10000, 10000);
    const Handle connection(WinHttpConnect(session.get(), host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!connection) return std::nullopt;
    const Handle request(WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request || !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) {
        return std::nullopt;
    }
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size,
                             nullptr) || status != 200) {
        return std::nullopt;
    }
    DWORD length = 0;
    size = sizeof(length);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &length, &size, nullptr)) length = 0;
    std::string body;
    char buffer[16384];
    DWORD read = 0;
    for (;;) {
        if (!WinHttpReadData(request.get(), buffer, sizeof(buffer), &read)) return std::nullopt;
        if (!read) return body;
        body.append(buffer, read);
        if (body.size() > limit) return std::nullopt;
        if (progress && !progress(length ? static_cast<int>(std::min<std::size_t>(body.size() * 100 / length, 100)) : 0)) return std::nullopt;
    }
}

}  // namespace monilux
