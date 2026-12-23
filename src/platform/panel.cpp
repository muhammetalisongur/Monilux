#include "platform/panel.h"

#include <windows.h>
#include <comdef.h>
#include <wbemidl.h>

using Microsoft::WRL::ComPtr;

namespace monilux {
namespace {

ComPtr<IWbemClassObject> first_instance(IWbemServices* services, const wchar_t* class_name) {
    ComPtr<IEnumWbemClassObject> instances;
    ComPtr<IWbemClassObject> instance;
    if (FAILED(services->CreateInstanceEnum(_bstr_t(class_name), WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
                                            nullptr, &instances))) {
        return nullptr;
    }
    ULONG returned = 0;
    if (instances->Next(3000, 1, &instance, &returned) != WBEM_S_NO_ERROR) return nullptr;
    return instance;
}

class Sink final : public IWbemObjectSink {
public:
    Sink(HWND window, UINT message) : window_(window), message_(message) {}

    STDMETHODIMP QueryInterface(REFIID id, void** out) override {
        if (id != IID_IUnknown && id != IID_IWbemObjectSink) {
            *out = nullptr;
            return E_NOINTERFACE;
        }
        *out = static_cast<IWbemObjectSink*>(this);
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&references_); }
    STDMETHODIMP_(ULONG) Release() override {
        const ULONG left = InterlockedDecrement(&references_);
        if (!left) delete this;
        return left;
    }
    STDMETHODIMP Indicate(long count, IWbemClassObject** events) override {
        for (long i = 0; i < count; ++i) {
            _variant_t value;
            if (SUCCEEDED(events[i]->Get(L"Brightness", 0, &value, nullptr, nullptr)) && value.vt == VT_UI1) {
                PostMessageW(window_, message_, value.bVal, 0);
            }
        }
        return WBEM_S_NO_ERROR;
    }
    STDMETHODIMP SetStatus(long, HRESULT, BSTR, IWbemClassObject*) override { return WBEM_S_NO_ERROR; }

private:
    HWND window_;
    UINT message_;
    ULONG references_ = 0;
};

}  // namespace

Panel::Panel() = default;
Panel::~Panel() = default;

bool Panel::watch(HWND window, UINT message) {
    if (sink_) return true;
    if (!connect()) return false;
    ComPtr<IWbemObjectSink> sink = new Sink(window, message);
    if (FAILED(services_->ExecNotificationQueryAsync(_bstr_t(L"WQL"), _bstr_t(L"SELECT * FROM WmiMonitorBrightnessEvent"),
                                                     0, nullptr, sink.Get()))) {
        return false;
    }
    sink_ = sink;
    return true;
}

void Panel::unwatch() {
    if (sink_ && services_) services_->CancelAsyncCall(sink_.Get());
    sink_.Reset();
}

// The connection stays while the panel is watched.
void Panel::disconnect() {
    if (!sink_) services_.Reset();
}

bool Panel::connect() {
    if (services_) return true;
    ComPtr<IWbemLocator> locator;
    if (FAILED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&locator))) ||
        FAILED(locator->ConnectServer(_bstr_t(L"root\\wmi"), nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services_))) {
        return false;
    }
    if (FAILED(CoSetProxyBlanket(services_.Get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
                                 RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE))) {
        services_.Reset();
        return false;
    }
    return true;
}

std::optional<int> Panel::level() {
    if (!connect()) return std::nullopt;
    const auto instance = first_instance(services_.Get(), L"WmiMonitorBrightness");
    if (!instance) return std::nullopt;
    _variant_t value;
    if (FAILED(instance->Get(L"CurrentBrightness", 0, &value, nullptr, nullptr)) || value.vt != VT_UI1) return std::nullopt;
    return value.bVal;
}

bool Panel::set(int percent) {
    if (!connect()) return false;
    const auto instance = first_instance(services_.Get(), L"WmiMonitorBrightnessMethods");
    ComPtr<IWbemClassObject> type, signature, input;
    if (!instance ||
        FAILED(services_->GetObject(_bstr_t(L"WmiMonitorBrightnessMethods"), 0, nullptr, &type, nullptr)) ||
        FAILED(type->GetMethod(L"WmiSetBrightness", 0, &signature, nullptr)) ||
        FAILED(signature->SpawnInstance(0, &input))) {
        return false;
    }
    _variant_t timeout(1L), brightness(static_cast<BYTE>(percent)), path;
    if (FAILED(input->Put(L"Timeout", 0, &timeout, 0)) || FAILED(input->Put(L"Brightness", 0, &brightness, 0)) ||
        FAILED(instance->Get(L"__PATH", 0, &path, nullptr, nullptr)) || path.vt != VT_BSTR) {
        return false;
    }
    return SUCCEEDED(services_->ExecMethod(path.bstrVal, _bstr_t(L"WmiSetBrightness"), 0, nullptr, input.Get(), nullptr, nullptr));
}

}  // namespace monilux
