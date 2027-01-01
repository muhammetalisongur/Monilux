#include "platform/package.h"

#include <windows.h>
#include <appmodel.h>
#include <winrt/Windows.ApplicationModel.h>
#include <shobjidl_core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Services.Store.h>

#include <mutex>
#include <string>
#include <thread>

#include "core/reg_line.h"

namespace monilux {
namespace {

using winrt::Windows::ApplicationModel::StartupTask;
using winrt::Windows::ApplicationModel::StartupTaskState;

constexpr wchar_t kTask[] = L"Monilux";  // TaskId in the manifest

bool is_on(StartupTaskState state) { return state == StartupTaskState::Enabled || state == StartupTaskState::EnabledByPolicy; }

// The UI thread may not wait for these calls itself, so a thread of its own does.
template <typename Work>
bool ask(Work work) {
    bool answer = false;
    std::thread([&] {
        try {
            winrt::init_apartment();
            answer = work(StartupTask::GetAsync(kTask).get());
        } catch (const winrt::hresult_error&) {  // no such task in this package
        }
    }).join();
    return answer;
}

// A program started from a package runs outside of it, unless it is told to stay.
bool reg_outside(const std::wstring& arguments) {
    wchar_t folder[MAX_PATH];
    if (!GetSystemDirectoryW(folder, MAX_PATH)) return false;
    const std::wstring program = std::wstring(folder) + L"\\reg.exe";
    std::wstring line = L"\"" + program + L"\" " + arguments;
    STARTUPINFOW start{sizeof(start)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &process)) return false;
    DWORD code = 1;
    if (WaitForSingleObject(process.hProcess, 5000) == WAIT_OBJECT_0) GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code == 0;
}

using namespace winrt::Windows::Services::Store;
using winrt::Windows::Foundation::AsyncStatus;
using Updates = winrt::Windows::Foundation::Collections::IVectorView<StorePackageUpdate>;

std::mutex g_guard;
Updates g_updates{nullptr};  // what the Store offered last

// Its dialogs belong to a window of ours.
StoreContext store_of(HWND window) {
    const StoreContext context = StoreContext::GetDefault();
    winrt::check_hresult(context.as<::IInitializeWithWindow>()->Initialize(window));
    return context;
}

}  // namespace

bool is_packaged() {
    static const bool packaged = [] {
        UINT32 length = 0;
        return GetCurrentPackageFullName(&length, nullptr) == ERROR_INSUFFICIENT_BUFFER;
    }();
    return packaged;
}

bool write_user_value(const wchar_t* key, const wchar_t* name, unsigned long type, const void* data, unsigned long size) {
    if (!is_packaged()) return RegSetKeyValueW(HKEY_CURRENT_USER, key, name, type, data, size) == ERROR_SUCCESS;
    if (type == REG_DWORD) return reg_outside(reg_add_line(key, name, L"REG_DWORD", std::to_wstring(*static_cast<const DWORD*>(data))));
    if (type == REG_SZ) return reg_outside(reg_add_line(key, name, L"REG_SZ", static_cast<const wchar_t*>(data)));
    return reg_outside(reg_add_line(key, name, L"REG_BINARY", hex_digits({static_cast<const std::uint8_t*>(data), size})));
}

bool delete_user_value(const wchar_t* key, const wchar_t* name) {
    if (!is_packaged()) return RegDeleteKeyValueW(HKEY_CURRENT_USER, key, name) == ERROR_SUCCESS;
    return reg_outside(reg_delete_line(key, name));
}

bool ask_store_update(HWND window, unsigned message) {
    try {
        store_of(window).GetAppAndOptionalStorePackageUpdatesAsync().Completed([window, message](const auto& asked, AsyncStatus status) {
            WPARAM answer = 2;
            try {
                if (status == AsyncStatus::Completed) {
                    const Updates found = asked.GetResults();
                    const std::lock_guard lock(g_guard);
                    g_updates = found;
                    answer = found.Size() ? 1 : 0;
                }
            } catch (const winrt::hresult_error&) {
            }
            PostMessageW(window, message, answer, 0);
        });
        return true;
    } catch (const winrt::hresult_error&) {  // not from the Store at all
        return false;
    }
}

bool install_store_update(HWND window, unsigned message) {
    try {
        Updates updates{nullptr};
        {
            const std::lock_guard lock(g_guard);
            updates = g_updates;
        }
        if (!updates || !updates.Size()) return false;
        RegisterApplicationRestart(nullptr, RESTART_NO_CRASH | RESTART_NO_HANG | RESTART_NO_REBOOT);  // started again once it is replaced
        const auto work = store_of(window).RequestDownloadAndInstallStorePackageUpdatesAsync(updates);
        work.Progress([window, message](const auto&, const StorePackageUpdateStatus& status) {
            // The last fifth is the installing.
            PostMessageW(window, message, status.PackageDownloadProgress >= 0.8 ? 101 : static_cast<WPARAM>(status.PackageDownloadProgress * 125), 0);
        });
        work.Completed([window, message](const auto& done, AsyncStatus status) {
            bool whole = false;
            try {
                whole = status == AsyncStatus::Completed && done.GetResults().OverallState() == StorePackageUpdateState::Completed;
            } catch (const winrt::hresult_error&) {
            }
            if (!whole) PostMessageW(window, message, 102, 0);
        });
        return true;
    } catch (const winrt::hresult_error&) {
        return false;
    }
}

bool startup_task_enabled() {
    return ask([](const StartupTask& task) { return is_on(task.State()); });
}

bool set_startup_task(bool enabled) {
    return ask([enabled](const StartupTask& task) {
        if (enabled) return is_on(task.RequestEnableAsync().get());
        task.Disable();
        return !is_on(task.State());
    });
}

}  // namespace monilux
