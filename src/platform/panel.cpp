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

}  // namespace

Panel::Panel() = default;
Panel::~Panel() = default;

void Panel::disconnect() { services_.Reset(); }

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
