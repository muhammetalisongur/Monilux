#include "platform/sound_share.h"

#include <audioclient.h>
#include <avrt.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "core/event_log.h"
#include "platform/displays.h"
#include "platform/sound.h"

namespace monilux {
namespace {

using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

constexpr REFERENCE_TIME kBuffer = 2'000'000;  // 200 ms, room only: the delay is kLeadMs
constexpr UINT32 kLeadMs = 20;                 // kept ahead of each output, against gaps
constexpr DWORD kQuietMs = 2000;               // after this long without sound the outputs are let go
constexpr DWORD kSettleMs = 800;               // Windows reports one change several times

struct CoFree {
    void operator()(void* memory) const { CoTaskMemFree(memory); }
};

class Watcher : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IMMNotificationClient> {
public:
    explicit Watcher(HANDLE change) : change_(change) {}
    STDMETHODIMP OnDeviceStateChanged(LPCWSTR, DWORD) override { return tell(); }
    STDMETHODIMP OnDeviceAdded(LPCWSTR) override { return tell(); }
    STDMETHODIMP OnDeviceRemoved(LPCWSTR) override { return tell(); }
    STDMETHODIMP OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override { return flow == eRender && role == eMultimedia ? tell() : S_OK; }
    STDMETHODIMP OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

private:
    HRESULT tell() {
        SetEvent(change_);
        return S_OK;
    }
    HANDLE change_;
};

// What is copied has the volume of Windows in it already, unless the device itself does that part;
// then the copies follow it here.
class Loudness : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IAudioEndpointVolumeCallback> {
public:
    explicit Loudness(ComPtr<IAudioEndpointVolume> volume) : volume_(std::move(volume)) {
        volume_->QueryHardwareSupport(&by_device_);
        read();
    }
    STDMETHODIMP OnNotify(AUDIO_VOLUME_NOTIFICATION_DATA*) override {
        read();
        return S_OK;
    }
    float gain() const { return gain_; }

private:
    void read() {
        float decibels = 0;
        BOOL muted = FALSE;
        if (FAILED(volume_->GetMasterVolumeLevel(&decibels)) || FAILED(volume_->GetMute(&muted))) return;
        if (muted) gain_ = 0.0f;
        else gain_ = by_device_ & ENDPOINT_HARDWARE_SUPPORT_VOLUME ? std::min(1.0f, std::pow(10.0f, decibels / 20.0f)) : 1.0f;
    }
    ComPtr<IAudioEndpointVolume> volume_;
    DWORD by_device_ = 0;
    std::atomic<float> gain_ = 1.0f;
};

struct Output {
    ComPtr<IAudioClient> client;
    ComPtr<IAudioRenderClient> render;
    UINT32 size = 0;
    bool playing = false;
    UINT32 least = UINT32_MAX;  // the smallest reserve of the last second
    int packets = 0;

    bool open(IMMDevice* device, const WAVEFORMATEX* format) {
        return SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client)) &&
               SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                                            kBuffer, 0, format, nullptr)) &&
               SUCCEEDED(client->GetBufferSize(&size)) && SUCCEEDED(client->GetService(IID_PPV_ARGS(&render)));
    }

    void rest() {
        if (!playing) return;
        client->Stop();
        client->Reset();
        playing = false;
        least = UINT32_MAX;
        packets = 0;
    }

    // The clocks of two outputs differ a little: one that ran dry gets its lead again, one that kept
    // more in reserve than it needed for a second leaves a packet out, so the delay does not grow.
    bool play(const float* samples, UINT32 frames, UINT32 channels, UINT32 lead, float gain) {
        UINT32 waiting = 0;
        if (FAILED(client->GetCurrentPadding(&waiting))) return false;
        least = std::min(least, waiting);
        if (++packets >= 100) {
            const bool late = least > lead / 2 + frames;
            least = UINT32_MAX;
            packets = 0;
            if (late) return true;
        }
        if (waiting > lead * 3 + frames) return true;
        BYTE* room = nullptr;
        if (waiting == 0 && lead + frames <= size) {
            if (FAILED(render->GetBuffer(lead, &room))) return false;
            render->ReleaseBuffer(lead, AUDCLNT_BUFFERFLAGS_SILENT);
        }
        if (waiting + lead + frames > size) return true;
        if (FAILED(render->GetBuffer(frames, &room))) return false;
        if (samples) {
            auto* target = reinterpret_cast<float*>(room);
            for (std::size_t i = 0; i < std::size_t{frames} * channels; ++i) target[i] = samples[i] * gain;
        }
        render->ReleaseBuffer(frames, samples ? 0 : AUDCLNT_BUFFERFLAGS_SILENT);
        if (!playing) playing = SUCCEEDED(client->Start());
        return playing;
    }
};

bool is_float(const WAVEFORMATEX& format) {
    if (format.wBitsPerSample != 32) return false;
    if (format.wFormatTag == WAVE_FORMAT_IEEE_FLOAT) return true;
    // Its first field is the tag of the plain format.
    return format.wFormatTag == WAVE_FORMAT_EXTENSIBLE && reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(format).SubFormat.Data1 == WAVE_FORMAT_IEEE_FLOAT;
}

enum class Ended { asked, nothing_to_do, failed };

// Until `stop` or `change`.
Ended share(IMMDeviceEnumerator* devices, HANDLE stop, HANDLE change) {
    std::vector<std::wstring> displays;
    for (const Display& display : active_displays()) {
        if (!display.internal) displays.push_back(display.id);
    }
    const auto found = sound_outputs(displays);
    const auto source = std::find_if(found.begin(), found.end(), [](const auto& entry) { return entry.second.current; });
    if (source == found.end() || found.size() < 2) return Ended::nothing_to_do;

    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> capture;
    ComPtr<IAudioEndpointVolume> volume;
    WAVEFORMATEX* mix = nullptr;
    if (FAILED(devices->GetDevice(source->second.id.c_str(), &device)) || FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client)) ||
        FAILED(client->GetMixFormat(&mix))) {
        return Ended::failed;
    }
    const std::unique_ptr<WAVEFORMATEX, CoFree> format(mix);
    if (!is_float(*format)) return Ended::nothing_to_do;
    const std::unique_ptr<void, decltype(&CloseHandle)> heard(CreateEventW(nullptr, FALSE, FALSE, nullptr), &CloseHandle);
    if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK, kBuffer, 0, format.get(), nullptr)) ||
        FAILED(client->SetEventHandle(heard.get())) || FAILED(client->GetService(IID_PPV_ARGS(&capture))) ||
        FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &volume))) {
        return Ended::failed;
    }
    std::vector<Output> outputs;
    for (const auto& [display, sound] : found) {
        if (sound.current) continue;
        ComPtr<IMMDevice> other;
        Output output;
        if (FAILED(devices->GetDevice(sound.id.c_str(), &other)) || !output.open(other.Get(), format.get())) return Ended::failed;
        outputs.push_back(std::move(output));
    }
    const auto loudness = Make<Loudness>(volume);
    volume->RegisterControlChangeNotify(loudness.Get());
    log_event("sound shared with " + std::to_string(outputs.size()) + " more");

    const UINT32 channels = format->nChannels, lead = format->nSamplesPerSec * kLeadMs / 1000;
    const HANDLE events[] = {stop, change, heard.get()};
    ULONGLONG last_sound = 0;
    bool active = false;
    Ended ended = Ended::asked;
    if (FAILED(client->Start())) ended = Ended::failed;
    while (ended == Ended::asked) {
        const DWORD what = WaitForMultipleObjects(3, events, FALSE, active ? kQuietMs : INFINITE);
        if (what == WAIT_OBJECT_0 || what == WAIT_OBJECT_0 + 1 || what == WAIT_FAILED) break;
        UINT32 frames = 0;
        HRESULT result = S_OK;
        while (SUCCEEDED(result = capture->GetNextPacketSize(&frames)) && frames) {
            BYTE* data = nullptr;
            DWORD flags = 0;
            if (FAILED(result = capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) break;
            const auto* samples = flags & AUDCLNT_BUFFERFLAGS_SILENT ? nullptr : reinterpret_cast<const float*>(data);
            if (samples && std::all_of(samples, samples + std::size_t{frames} * channels, [](float value) { return value == 0; })) samples = nullptr;
            if (samples) {
                last_sound = GetTickCount64();
                active = true;
            }
            if (active) {
                for (Output& output : outputs) {
                    if (!output.play(samples, frames, channels, lead, loudness->gain())) result = E_FAIL;
                }
            }
            capture->ReleaseBuffer(frames);
            if (FAILED(result)) break;
        }
        if (FAILED(result)) ended = Ended::failed;
        if (active && GetTickCount64() - last_sound >= kQuietMs) {
            for (Output& output : outputs) output.rest();
            active = false;
        }
    }
    client->Stop();
    for (Output& output : outputs) output.rest();
    volume->UnregisterControlChangeNotify(loudness.Get());
    return ended;
}

}  // namespace

SoundShare::SoundShare()
    : stop_(CreateEventW(nullptr, TRUE, FALSE, nullptr)), change_(CreateEventW(nullptr, FALSE, FALSE, nullptr)), thread_([this] { run(); }) {}

SoundShare::~SoundShare() {
    SetEvent(stop_);
    thread_.join();
    CloseHandle(stop_);
    CloseHandle(change_);
}

void SoundShare::run() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
    DWORD task = 0;
    const HANDLE priority = AvSetMmThreadCharacteristicsW(L"Audio", &task);
    {
        ComPtr<IMMDeviceEnumerator> devices;
        const auto watcher = Make<Watcher>(change_);
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) &&
            SUCCEEDED(devices->RegisterEndpointNotificationCallback(watcher.Get()))) {
            const HANDLE events[] = {stop_, change_};
            int failures = 0;
            for (;;) {
                const Ended ended = share(devices.Get(), stop_, change_);
                // An output that has just appeared may not be ready: a few more tries, then only on a change.
                const bool again = ended == Ended::asked || (ended == Ended::failed && ++failures < 5);
                if (!again && WaitForMultipleObjects(2, events, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) break;
                if (ended != Ended::failed || !again) failures = 0;
                if (WaitForSingleObject(stop_, kSettleMs) == WAIT_OBJECT_0) break;
                ResetEvent(change_);
            }
            devices->UnregisterEndpointNotificationCallback(watcher.Get());
        }
    }
    if (priority) AvRevertMmThreadCharacteristics(priority);
    CoUninitialize();
}

}  // namespace monilux
