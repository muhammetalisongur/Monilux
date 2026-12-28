#include "platform/sound_watch.h"

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <vector>

#include "platform/sound.h"

namespace monilux {

using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

namespace {

class Listener : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IMMNotificationClient, IAudioEndpointVolumeCallback> {
public:
    Listener(HWND window, UINT message) : window_(window), message_(message) {}
    STDMETHODIMP OnDeviceStateChanged(LPCWSTR, DWORD) override { return tell(1); }
    STDMETHODIMP OnDeviceAdded(LPCWSTR) override { return tell(1); }
    STDMETHODIMP OnDeviceRemoved(LPCWSTR) override { return tell(1); }
    STDMETHODIMP OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override { return flow == eRender && role == eMultimedia ? tell(1) : S_OK; }
    STDMETHODIMP OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
    STDMETHODIMP OnNotify(AUDIO_VOLUME_NOTIFICATION_DATA* data) override { return data && data->guidEventContext == kOwnVolumeChange ? S_OK : tell(0); }

private:
    HRESULT tell(WPARAM what) {
        PostMessageW(window_, message_, what, 0);
        return S_OK;
    }
    HWND window_;
    UINT message_;
};

}  // namespace

struct SoundWatch::Parts {
    ComPtr<Listener> listener;
    ComPtr<IMMDeviceEnumerator> devices;
    std::vector<ComPtr<IAudioEndpointVolume>> volumes;
};

SoundWatch::SoundWatch(HWND window, UINT message) : parts_(std::make_unique<Parts>()) {
    parts_->listener = Microsoft::WRL::Make<Listener>(window, message);
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&parts_->devices)))) return;
    parts_->devices->RegisterEndpointNotificationCallback(parts_->listener.Get());
    ComPtr<IMMDeviceCollection> outputs;
    UINT count = 0;
    if (FAILED(parts_->devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &outputs)) || FAILED(outputs->GetCount(&count))) return;
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        ComPtr<IAudioEndpointVolume> volume;
        if (FAILED(outputs->Item(i, &device)) || FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &volume))) continue;
        if (SUCCEEDED(volume->RegisterControlChangeNotify(parts_->listener.Get()))) parts_->volumes.push_back(std::move(volume));
    }
}

SoundWatch::~SoundWatch() {
    for (const auto& volume : parts_->volumes) volume->UnregisterControlChangeNotify(parts_->listener.Get());
    if (parts_->devices) parts_->devices->UnregisterEndpointNotificationCallback(parts_->listener.Get());
}

}  // namespace monilux
