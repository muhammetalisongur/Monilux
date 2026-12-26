#include "core/tween.h"

#include <cmath>

namespace monilux {

void Tween::set(float value) {
    from_ = to_ = value;
    start_ = 0;
    duration_ = 0;
}

void Tween::aim(float target, std::uint64_t now, std::uint32_t duration, Ease ease) {
    if (target == to_ && duration != 0) return;
    from_ = at(now);
    to_ = target;
    start_ = now;
    duration_ = duration;
    ease_ = ease;
}

float Tween::at(std::uint64_t now) const {
    if (done(now)) return to_;
    if (now <= start_) return from_;
    const float left = 1.0f - static_cast<float>(now - start_) / static_cast<float>(duration_);
    if (ease_ == Ease::out) return to_ + (from_ - to_) * left * left * left;
    // Both curves can be solved for their parameter: the time is u^3, or 1 - (1 - u)^3.
    const float u = ease_ == Ease::arrive ? std::cbrt(1.0f - left) : 1.0f - std::cbrt(left);
    return from_ + (to_ - from_) * u * u * (3.0f - 2.0f * u);
}

}  // namespace monilux
