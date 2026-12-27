#include "platform/package.h"

#include <windows.h>
#include <appmodel.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>

#include <thread>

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

}  // namespace

bool is_packaged() {
    static const bool packaged = [] {
        UINT32 length = 0;
        return GetCurrentPackageFullName(&length, nullptr) == ERROR_INSUFFICIENT_BUFFER;
    }();
    return packaged;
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
