#include <windows.h>

#include <memory>

#include "app/command_client.h"
#include "app/controller.h"

namespace {

std::unique_ptr<monilux::Controller> g_controller;

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_DESTROY) {
        g_controller.reset();
        PostQuitMessage(0);
        return 0;
    }
    if (g_controller && g_controller->handle(message, wparam, lparam)) return message == WM_COPYDATA;
    return DefWindowProcW(window, message, wparam, lparam);
}

}  // namespace

int WINAPI wWinMain(_In_ HINSTANCE instance, _In_opt_ HINSTANCE, _In_ PWSTR, _In_ int) {
    // Only DLLs from System32 may be loaded by name.
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);

    if (__argc > 1) return monilux::run_command_line(__argc, __wargv);

    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\Monilux.Instance");
    // One without its window is on its way out, held up by a monitor that has yet to answer: it is
    // waited for, or an update that starts the new program would leave none running.
    for (int tries = 0; mutex && GetLastError() == ERROR_ALREADY_EXISTS; ++tries) {
        if (tries == 75) return 0;
        CloseHandle(mutex);
        Sleep(200);
        if (FindWindowW(monilux::kMainClass, nullptr)) return 0;
        mutex = CreateMutexW(nullptr, FALSE, L"Local\\Monilux.Instance");
    }
    if (!mutex) return 0;

    // Screen readers call into the windows through COM, on this thread.
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSEXW window_class{sizeof(window_class)};
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = monilux::kMainClass;
    if (!RegisterClassExW(&window_class)) return 1;

    // A hidden top-level window, not a message-only one: it must receive broadcasts.
    HWND window = CreateWindowExW(0, monilux::kMainClass, L"Monilux", WS_OVERLAPPED, 0, 0, 0, 0,
                                  nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    g_controller = std::make_unique<monilux::Controller>(instance, window);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CloseHandle(mutex);
    return static_cast<int>(msg.wParam);
}
