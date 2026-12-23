#include "core/refresh_gate.h"

namespace monilux {

bool RefreshGate::request() {
    if (pending_) return false;
    pending_ = true;
    stale_ = false;
    return true;
}

void RefreshGate::changed() {
    if (pending_) stale_ = true;
}

bool RefreshGate::accept() {
    pending_ = false;
    return !stale_;
}

}  // namespace monilux
