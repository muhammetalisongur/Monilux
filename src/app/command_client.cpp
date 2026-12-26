#include "app/command_client.h"

#include <string>
#include <vector>

#include "app/language.h"
#include "core/command.h"

namespace monilux {
namespace {

std::string g_answer;
int g_code = static_cast<int>(CommandResult::refused);

LRESULT CALLBACK answer_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message != WM_COPYDATA) return DefWindowProcW(window, message, wparam, lparam);
    const auto& data = *reinterpret_cast<const COPYDATASTRUCT*>(lparam);
    g_code = static_cast<int>(data.dwData);
    g_answer.assign(static_cast<const char*>(data.lpData), data.cbData);
    return TRUE;
}

// To where the output was sent, else to the console Monilux was started from.
void print(const std::string& text) {
    if (text.empty()) return;
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    const DWORD type = out && out != INVALID_HANDLE_VALUE ? GetFileType(out) : FILE_TYPE_UNKNOWN;
    DWORD written = 0;
    if (type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE) {
        WriteFile(out, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
        return;
    }
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;
    out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (out == INVALID_HANDLE_VALUE) return;
    const std::wstring wide = L"\n" + widen(text);
    WriteConsoleW(out, wide.data(), static_cast<DWORD>(wide.size()), &written, nullptr);
    CloseHandle(out);
}

int finish(CommandResult result, const std::string& text) {
    print(text);
    return static_cast<int>(result);
}

}  // namespace

int run_command_line(int count, wchar_t** arguments) {
    std::vector<std::string> list;
    std::string joined;
    for (int i = 1; i < count; ++i) {
        list.push_back(narrow(arguments[i]));
        joined += list.back() + '\n';
    }
    const Command command = parse_command(list);
    if (!command.error.empty()) return finish(CommandResult::usage, "Monilux: " + command.error + "\n\n" + command_help());
    if (command.help) return finish(CommandResult::done, command_help());
    if (joined.size() > kMostCommandBytes) return finish(CommandResult::usage, "Monilux: too long\n");

    const HWND running = FindWindowW(kMainClass, nullptr);
    if (!running) return finish(CommandResult::not_running, "Monilux is not running\n");
    WNDCLASSEXW window_class{sizeof(window_class)};
    window_class.lpfnWndProc = answer_proc;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.lpszClassName = L"Monilux.Answer";
    RegisterClassExW(&window_class);
    const HWND window = CreateWindowExW(0, window_class.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                        window_class.hInstance, nullptr);
    COPYDATASTRUCT data{kCommandData, static_cast<DWORD>(joined.size()), joined.data()};
    DWORD_PTR handled = 0;
    // The answer arrives while this call waits.
    if (!SendMessageTimeoutW(running, WM_COPYDATA, reinterpret_cast<WPARAM>(window), reinterpret_cast<LPARAM>(&data),
                             SMTO_ABORTIFHUNG, 5000, &handled) || !handled) {
        return finish(CommandResult::not_running, "Monilux did not answer\n");
    }
    print(g_answer);
    return g_code;
}

}  // namespace monilux
