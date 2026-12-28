#include "ui/accessibility.h"

#include <algorithm>
#include <utility>

namespace monilux {

struct Accessibility::State {
    HWND window = nullptr;  // null once detached: late calls answer "gone"
    std::wstring name;
    AccessSource source;

    std::vector<AccessNode> nodes() const { return window ? source.nodes() : std::vector<AccessNode>{}; }
};

namespace {

using State = Accessibility::State;

BSTR text(const std::wstring& value) { return SysAllocStringLen(value.data(), static_cast<UINT>(value.size())); }

void put_bool(VARIANT* result, bool value) {
    result->vt = VT_BOOL;
    result->boolVal = value ? VARIANT_TRUE : VARIANT_FALSE;
}

void put_int(VARIANT* result, int value) {
    result->vt = VT_I4;
    result->lVal = value;
}

void put_text(VARIANT* result, const std::wstring& value) {
    result->vt = VT_BSTR;
    result->bstrVal = text(value);
}

UiaRect screen_rect(HWND window, const RECT& client) {
    POINT corners[2] = {{client.left, client.top}, {client.right, client.bottom}};
    MapWindowPoints(window, nullptr, corners, 2);  // keeps a mirrored window right way round
    return {static_cast<double>(std::min(corners[0].x, corners[1].x)), static_cast<double>(corners[0].y),
            static_cast<double>(std::abs(corners[1].x - corners[0].x)), static_cast<double>(corners[1].y - corners[0].y)};
}

class Root;
IRawElementProviderFragmentRoot* make_root(const std::shared_ptr<State>& state);

// One control. It keeps the id only, and looks itself up on every call.
class Node final : public IRawElementProviderSimple,
                   public IRawElementProviderFragment,
                   public IInvokeProvider,
                   public IToggleProvider,
                   public ISelectionItemProvider,
                   public IRangeValueProvider,
                   public IValueProvider {
public:
    Node(std::shared_ptr<State> state, std::wstring id) : state_(std::move(state)), id_(std::move(id)) {}

    IFACEMETHODIMP QueryInterface(REFIID wanted, void** result) override {
        if (wanted == __uuidof(IUnknown) || wanted == __uuidof(IRawElementProviderSimple)) {
            *result = static_cast<IRawElementProviderSimple*>(this);
        } else if (wanted == __uuidof(IRawElementProviderFragment)) {
            *result = static_cast<IRawElementProviderFragment*>(this);
        } else if (wanted == __uuidof(IInvokeProvider)) {
            *result = static_cast<IInvokeProvider*>(this);
        } else if (wanted == __uuidof(IToggleProvider)) {
            *result = static_cast<IToggleProvider*>(this);
        } else if (wanted == __uuidof(ISelectionItemProvider)) {
            *result = static_cast<ISelectionItemProvider*>(this);
        } else if (wanted == __uuidof(IRangeValueProvider)) {
            *result = static_cast<IRangeValueProvider*>(this);
        } else if (wanted == __uuidof(IValueProvider)) {
            *result = static_cast<IValueProvider*>(this);
        } else {
            *result = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&references_); }
    IFACEMETHODIMP_(ULONG) Release() override {
        const ULONG left = InterlockedDecrement(&references_);
        if (!left) delete this;
        return left;
    }

    IFACEMETHODIMP get_ProviderOptions(ProviderOptions* result) override {
        *result = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    IFACEMETHODIMP GetPatternProvider(PATTERNID pattern, IUnknown** result) override {
        *result = nullptr;
        const auto node = find();
        if (!node) return UIA_E_ELEMENTNOTAVAILABLE;
        const bool offered = (pattern == UIA_InvokePatternId && node->invokable) ||
                             (pattern == UIA_TogglePatternId && node->toggled) ||
                             (pattern == UIA_SelectionItemPatternId && node->selected) ||
                             (pattern == UIA_RangeValuePatternId && node->range) ||
                             (pattern == UIA_ValuePatternId &&
                              (node->type == UIA_EditControlTypeId || node->type == UIA_ComboBoxControlTypeId));
        if (offered) {
            AddRef();
            *result = static_cast<IRawElementProviderSimple*>(this);
        }
        return S_OK;
    }
    IFACEMETHODIMP GetPropertyValue(PROPERTYID property, VARIANT* result) override {
        result->vt = VT_EMPTY;
        const auto node = find();
        if (!node) return UIA_E_ELEMENTNOTAVAILABLE;
        if (property == UIA_NamePropertyId) put_text(result, node->name);
        else if (property == UIA_AutomationIdPropertyId) put_text(result, node->id);
        else if (property == UIA_ControlTypePropertyId) put_int(result, node->type);
        else if (property == UIA_IsKeyboardFocusablePropertyId) put_bool(result, node->type != UIA_TextControlTypeId);
        else if (property == UIA_HasKeyboardFocusPropertyId) put_bool(result, node->focused);
        else if (property == UIA_IsEnabledPropertyId) put_bool(result, node->enabled);
        else if (property == UIA_IsControlElementPropertyId || property == UIA_IsContentElementPropertyId) put_bool(result, true);
        return S_OK;
    }
    IFACEMETHODIMP get_HostRawElementProvider(IRawElementProviderSimple** result) override {
        *result = nullptr;
        return S_OK;
    }

    IFACEMETHODIMP Navigate(NavigateDirection direction, IRawElementProviderFragment** result) override {
        *result = nullptr;
        if (direction == NavigateDirection_Parent) {
            IRawElementProviderFragmentRoot* root = make_root(state_);
            root->QueryInterface(__uuidof(IRawElementProviderFragment), reinterpret_cast<void**>(result));
            root->Release();
            return S_OK;
        }
        if (direction != NavigateDirection_NextSibling && direction != NavigateDirection_PreviousSibling) return S_OK;
        const auto nodes = state_->nodes();
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (nodes[i].id != id_) continue;
            const std::size_t other = direction == NavigateDirection_NextSibling ? i + 1 : i - 1;
            if (other < nodes.size()) *result = new Node(state_, nodes[other].id);
            break;
        }
        return S_OK;
    }
    IFACEMETHODIMP GetRuntimeId(SAFEARRAY** result) override {
        const int parts[] = {UiaAppendRuntimeId, static_cast<int>(std::hash<std::wstring>{}(id_))};
        *result = SafeArrayCreateVector(VT_I4, 0, 2);
        if (!*result) return E_OUTOFMEMORY;
        for (LONG i = 0; i < 2; ++i) SafeArrayPutElement(*result, &i, const_cast<int*>(&parts[i]));
        return S_OK;
    }
    IFACEMETHODIMP get_BoundingRectangle(UiaRect* result) override {
        const auto node = find();
        if (!node) return UIA_E_ELEMENTNOTAVAILABLE;
        *result = screen_rect(state_->window, node->rect);
        return S_OK;
    }
    IFACEMETHODIMP GetEmbeddedFragmentRoots(SAFEARRAY** result) override {
        *result = nullptr;
        return S_OK;
    }
    IFACEMETHODIMP SetFocus() override { return S_OK; }
    IFACEMETHODIMP get_FragmentRoot(IRawElementProviderFragmentRoot** result) override {
        *result = make_root(state_);
        return S_OK;
    }

    // IInvokeProvider, IToggleProvider and ISelectionItemProvider all press the control.
    IFACEMETHODIMP Invoke() override { return press(); }
    IFACEMETHODIMP Toggle() override { return press(); }
    IFACEMETHODIMP get_ToggleState(ToggleState* result) override {
        const auto node = find();
        if (!node) return UIA_E_ELEMENTNOTAVAILABLE;
        *result = node->toggled.value_or(false) ? ToggleState_On : ToggleState_Off;
        return S_OK;
    }
    IFACEMETHODIMP Select() override { return press(); }
    IFACEMETHODIMP AddToSelection() override { return press(); }
    IFACEMETHODIMP RemoveFromSelection() override { return UIA_E_INVALIDOPERATION; }
    IFACEMETHODIMP get_IsSelected(BOOL* result) override {
        const auto node = find();
        if (!node) return UIA_E_ELEMENTNOTAVAILABLE;
        *result = node->selected.value_or(false) ? TRUE : FALSE;
        return S_OK;
    }
    IFACEMETHODIMP get_SelectionContainer(IRawElementProviderSimple** result) override {
        *result = nullptr;
        return S_OK;
    }

    IFACEMETHODIMP SetValue(double value) override {
        if (!find()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (state_->source.set_range) state_->source.set_range(id_, std::clamp(static_cast<int>(value + 0.5), 0, 100));
        return S_OK;
    }
    IFACEMETHODIMP get_Value(double* result) override {
        const auto node = find();
        if (!node) return UIA_E_ELEMENTNOTAVAILABLE;
        *result = node->range.value_or(0);
        return S_OK;
    }
    IFACEMETHODIMP get_Maximum(double* result) override { return *result = 100, S_OK; }
    IFACEMETHODIMP get_Minimum(double* result) override { return *result = 0, S_OK; }
    IFACEMETHODIMP get_LargeChange(double* result) override { return *result = 10, S_OK; }
    IFACEMETHODIMP get_SmallChange(double* result) override { return *result = 1, S_OK; }
    IFACEMETHODIMP get_IsReadOnly(BOOL* result) override { return *result = FALSE, S_OK; }

    IFACEMETHODIMP SetValue(LPCWSTR value) override {
        if (!find()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (state_->source.set_value) state_->source.set_value(id_, value ? value : L"");
        return S_OK;
    }
    IFACEMETHODIMP get_Value(BSTR* result) override {
        const auto node = find();
        if (!node) return UIA_E_ELEMENTNOTAVAILABLE;
        *result = text(node->value);
        return S_OK;
    }

private:
    std::optional<AccessNode> find() const {
        for (AccessNode& node : state_->nodes()) {
            if (node.id == id_) return std::move(node);
        }
        return std::nullopt;
    }
    HRESULT press() {
        if (!find()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (state_->source.invoke) state_->source.invoke(id_);
        return S_OK;
    }

    std::shared_ptr<State> state_;
    std::wstring id_;
    LONG references_ = 1;
};

class Root final : public IRawElementProviderSimple,
                   public IRawElementProviderFragment,
                   public IRawElementProviderFragmentRoot {
public:
    explicit Root(std::shared_ptr<State> state) : state_(std::move(state)) {}

    IFACEMETHODIMP QueryInterface(REFIID wanted, void** result) override {
        if (wanted == __uuidof(IUnknown) || wanted == __uuidof(IRawElementProviderSimple)) {
            *result = static_cast<IRawElementProviderSimple*>(this);
        } else if (wanted == __uuidof(IRawElementProviderFragment)) {
            *result = static_cast<IRawElementProviderFragment*>(this);
        } else if (wanted == __uuidof(IRawElementProviderFragmentRoot)) {
            *result = static_cast<IRawElementProviderFragmentRoot*>(this);
        } else {
            *result = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&references_); }
    IFACEMETHODIMP_(ULONG) Release() override {
        const ULONG left = InterlockedDecrement(&references_);
        if (!left) delete this;
        return left;
    }

    IFACEMETHODIMP get_ProviderOptions(ProviderOptions* result) override {
        *result = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    IFACEMETHODIMP GetPatternProvider(PATTERNID, IUnknown** result) override {
        *result = nullptr;
        return S_OK;
    }
    IFACEMETHODIMP GetPropertyValue(PROPERTYID property, VARIANT* result) override {
        result->vt = VT_EMPTY;
        if (property == UIA_NamePropertyId) put_text(result, state_->name);
        return S_OK;
    }
    IFACEMETHODIMP get_HostRawElementProvider(IRawElementProviderSimple** result) override {
        *result = nullptr;
        return state_->window ? UiaHostProviderFromHwnd(state_->window, result) : S_OK;
    }
    IFACEMETHODIMP Navigate(NavigateDirection direction, IRawElementProviderFragment** result) override {
        *result = nullptr;
        if (direction != NavigateDirection_FirstChild && direction != NavigateDirection_LastChild) return S_OK;
        const auto nodes = state_->nodes();
        if (!nodes.empty()) *result = new Node(state_, direction == NavigateDirection_FirstChild ? nodes.front().id : nodes.back().id);
        return S_OK;
    }
    IFACEMETHODIMP GetRuntimeId(SAFEARRAY** result) override { return *result = nullptr, S_OK; }
    IFACEMETHODIMP get_BoundingRectangle(UiaRect* result) override { return *result = {}, S_OK; }  // the window's own
    IFACEMETHODIMP GetEmbeddedFragmentRoots(SAFEARRAY** result) override { return *result = nullptr, S_OK; }
    IFACEMETHODIMP SetFocus() override { return S_OK; }
    IFACEMETHODIMP get_FragmentRoot(IRawElementProviderFragmentRoot** result) override {
        AddRef();
        *result = this;
        return S_OK;
    }
    IFACEMETHODIMP ElementProviderFromPoint(double x, double y, IRawElementProviderFragment** result) override {
        *result = nullptr;
        for (const AccessNode& node : state_->nodes()) {
            const UiaRect area = screen_rect(state_->window, node.rect);
            if (x >= area.left && x < area.left + area.width && y >= area.top && y < area.top + area.height) {
                *result = new Node(state_, node.id);  // the last one drawn is on top
            }
        }
        return S_OK;
    }
    IFACEMETHODIMP GetFocus(IRawElementProviderFragment** result) override {
        *result = nullptr;
        for (const AccessNode& node : state_->nodes()) {
            if (node.focused) {
                *result = new Node(state_, node.id);
                break;
            }
        }
        return S_OK;
    }

private:
    std::shared_ptr<State> state_;
    LONG references_ = 1;
};

IRawElementProviderFragmentRoot* make_root(const std::shared_ptr<State>& state) { return new Root(state); }

}  // namespace

std::optional<LRESULT> Accessibility::answer(HWND window, WPARAM wparam, LPARAM lparam, const std::wstring& name,
                                             AccessSource source) {
    if (static_cast<long>(lparam) != static_cast<long>(UiaRootObjectId)) return std::nullopt;
    if (!state_) state_ = std::make_shared<State>();
    state_->window = window;
    state_->name = name;
    state_->source = std::move(source);
    Root* root = new Root(state_);
    const LRESULT result = UiaReturnRawElementProvider(window, wparam, lparam, root);
    root->Release();
    return result;
}

void Accessibility::detach() {
    if (!state_) return;
    UiaReturnRawElementProvider(state_->window, 0, 0, nullptr);  // lets UI Automation drop what it holds
    state_->window = nullptr;
    state_->source = {};
    state_.reset();
}

}  // namespace monilux
