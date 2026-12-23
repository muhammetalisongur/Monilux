#include "core/tween.h"

namespace monilux {

void Tween::set(float value) {
    from_ = to_ = value;
    start_ = 0;
    duration_ = 0;
}

void Tween::aim(float target, std::uint64_t now, std::uint32_t duration) {
    if (target == to_ && duration != 0) return;
    from_ = at(now);
    to_ = target;
    start_ = now;
    duration_ = duration;
}

float Tween::at(std::uint64_t now) const {
    if (done(now)) return to_;
    if (now <= start_) return from_;
    const float left = 1.0f - static_cast<float>(now - start_) / static_cast<float>(duration_);
    return to_ + (from_ - to_) * left * left * left;
}

}  // namespace monilux
