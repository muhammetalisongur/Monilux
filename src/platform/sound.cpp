#include "platform/sound.h"

#include <windows.h>

#include <initguid.h>

#include <cfgmgr32.h>
#include <devpkey.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace monilux {
namespace {

using Microsoft::WRL::ComPtr;

// Windows has no documented call for choosing the output; this is the one its own sound settings use.
// Only the last of these is called, the others keep its place.
struct __declspec(uuid("f8679f50-850a-41cf-9c72-430f290290c8")) IPolicyConfig : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR id, ERole role) = 0;
};
constexpr CLSID kPolicyConfig = {0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};

std::optional<GUID> container_of(std::wstring instance) {
    DEVINST device = 0;
    if (CM_Locate_DevNodeW(&device, instance.data(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) return std::nullopt;
    GUID container{};
    DEVPROPTYPE type = 0;
    ULONG size = sizeof(container);
    if (CM_Get_DevNode_PropertyW(device, &DEVPKEY_Device_ContainerId, &type, reinterpret_cast<BYTE*>(&container), &size, 0) != CR_SUCCESS ||
        type != DEVPROP_TYPE_GUID) {
        return std::nullopt;
    }
    // What is built into the computer shares one container and tells nothing.
    constexpr GUID kComputer = {0, 0, 0, {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}};
    if (container == kComputer || container == GUID{}) return std::nullopt;
    return container;
}

std::wstring instance_of(const std::wstring& display) {
    wchar_t text[MAX_DEVICE_ID_LEN]{};
    DEVPROPTYPE type = 0;
    ULONG size = sizeof(text);
    const CONFIGRET result = CM_Get_Device_Interface_PropertyW(display.c_str(), &DEVPKEY_Device_InstanceId, &type, reinterpret_cast<BYTE*>(text), &size, 0);
    return result == CR_SUCCESS && type == DEVPROP_TYPE_STRING ? text : L"";
}

std::wstring id_of(IMMDevice* device) {
    LPWSTR text = nullptr;
    if (!device || FAILED(device->GetId(&text))) return {};
    std::wstring id = text;
    CoTaskMemFree(text);
    return id;
}

std::wstring output_for(IMMDeviceEnumerator* devices, ERole role) {
    ComPtr<IMMDevice> device;
    return SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, role, &device)) ? id_of(device.Get()) : L"";
}

int volume_of(IMMDevice* device) {
    ComPtr<IAudioEndpointVolume> volume;
    float level = 1;
    BOOL muted = FALSE;
    if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &volume)) || FAILED(volume->GetMasterVolumeLevelScalar(&level)) ||
        FAILED(volume->GetMute(&muted))) {
        return 100;
    }
    return muted ? 0 : std::clamp(static_cast<int>(std::lround(level * 100)), 0, 100);
}

}  // namespace

std::map<std::wstring, SoundOutput> sound_outputs(const std::vector<std::wstring>& displays) {
    std::map<std::wstring, SoundOutput> found;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDeviceCollection> outputs;
    UINT count = 0;
    if (displays.empty() || FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) ||
        FAILED(devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &outputs)) || FAILED(outputs->GetCount(&count))) {
        return found;
    }
    const std::wstring current = output_for(devices.Get(), eMultimedia);
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        if (FAILED(outputs->Item(i, &device))) continue;
        const std::wstring id = id_of(device.Get());
        const auto container = container_of(L"SWD\\MMDEVAPI\\" + id);
        if (id.empty() || !container) continue;
        for (const std::wstring& display : displays) {
            if (container_of(instance_of(display)) == container) found[display] = {id, id == current, volume_of(device.Get())};
        }
    }
    return found;
}

void set_output_volume(const std::wstring& output, int percent) {
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioEndpointVolume> volume;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) || FAILED(devices->GetDevice(output.c_str(), &device)) ||
        FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &volume))) {
        return;
    }
    volume->SetMasterVolumeLevelScalar(std::clamp(percent, 0, 100) / 100.0f, &kOwnVolumeChange);
    if (percent > 0) volume->SetMute(FALSE, &kOwnVolumeChange);
}

bool play_through(const std::wstring& output) {
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IPolicyConfig> policy;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) ||
        FAILED(CoCreateInstance(kPolicyConfig, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&policy)))) {
        return false;
    }
    const bool calls_too = output_for(devices.Get(), eCommunications) == output_for(devices.Get(), eMultimedia);
    if (FAILED(policy->SetDefaultEndpoint(output.c_str(), eConsole)) || FAILED(policy->SetDefaultEndpoint(output.c_str(), eMultimedia))) return false;
    if (calls_too) policy->SetDefaultEndpoint(output.c_str(), eCommunications);
    return output_for(devices.Get(), eMultimedia) == output;
}

}  // namespace monilux
