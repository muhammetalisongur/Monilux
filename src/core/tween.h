#pragma once

#include <cstdint>

namespace monilux {

// How a motion runs. `out` starts fast and slows down. The other two are the curves Windows
// opens and closes its own taskbar panels with: cubic-bezier(0, 0, 0, 1) and (1, 0, 1, 1).
enum class Ease { out, arrive, leave };

// An eased transition of one number. Times are in milliseconds.
class Tween {
public:
    void set(float value);  // jump
    // Move from the current value towards `target`; a duration of 0 jumps.
    void aim(float target, std::uint64_t now, std::uint32_t duration, Ease ease = Ease::out);
    float at(std::uint64_t now) const;
    float target() const { return to_; }
    bool done(std::uint64_t now) const { return now >= start_ + duration_; }

private:
    float from_ = 0, to_ = 0;
    std::uint64_t start_ = 0;
    std::uint32_t duration_ = 0;
    Ease ease_ = Ease::out;
};

}  // namespace monilux
