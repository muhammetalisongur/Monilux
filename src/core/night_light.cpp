#include "core/night_light.h"

#include <algorithm>
#include <array>

namespace monilux {
namespace {

// outer: header, "2A 06", time varint, "2A 2B 0E", length, inner, "00 00 00"
// inner: "43 42 01 00", "10 00" only while on, "D0 0A 02" once switched by hand,
//        "C6 14", change time varint, "00"
constexpr std::array<std::uint8_t, 10> kOuter{0x43, 0x42, 0x01, 0x00, 0x0A, 0x02, 0x01, 0x00, 0x2A, 0x06};
constexpr std::array<std::uint8_t, 3> kData{0x2A, 0x2B, 0x0E};
constexpr std::array<std::uint8_t, 4> kInner{0x43, 0x42, 0x01, 0x00};
constexpr std::array<std::uint8_t, 2> kOn{0x10, 0x00};
constexpr std::array<std::uint8_t, 3> kByHand{0xD0, 0x0A, 0x02};
constexpr std::array<std::uint8_t, 2> kChanged{0xC6, 0x14};
constexpr std::array<std::uint8_t, 3> kEnd{0x00, 0x00, 0x00};

// inner of the settings: "43 42 01 00", "02 01" with a schedule, "C2 0A" and a byte with own hours,
// "CA 14" and "CA 1E" with a time each, "CF 28" and the colour temperature unless it was never
// chosen, "CA 32" and "CA 3C" with a time each, "00". A time: "0E" hour, "2E" minute, "00", without
// the parts that are zero.
constexpr std::array<std::uint8_t, 2> kScheduled{0x02, 0x01}, kOwnHours{0xC2, 0x0A}, kFrom{0xCA, 0x14}, kUntil{0xCA, 0x1E},
    kKelvin{0xCF, 0x28}, kSunset{0xCA, 0x32}, kSunrise{0xCA, 0x3C};
constexpr int kCoolest = 6500, kKelvinPerPercent = 53, kUsualStrength = 48;

class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    template <std::size_t N>
    bool take(const std::array<std::uint8_t, N>& expected) {
        if (bytes_.size() - at_ < N || !std::equal(expected.begin(), expected.end(), bytes_.begin() + at_)) return false;
        at_ += N;
        return true;
    }
    bool varint(std::uint64_t* value = nullptr) {
        std::uint64_t sum = 0;
        for (int i = 0; i < 10 && at_ < bytes_.size(); ++i) {
            const std::uint8_t part = bytes_[at_++];
            sum |= static_cast<std::uint64_t>(part & 0x7F) << (7 * i);
            if (part & 0x80) continue;
            if (value) *value = sum;
            return true;
        }
        return false;
    }
    bool time() {
        for (const int field : {0x0E, 0x2E}) {
            if (at_ + 1 < bytes_.size() && bytes_[at_] == field) at_ += 2;
        }
        std::size_t end = 1;
        return byte(end) && end == 0;
    }
    std::size_t at() const { return at_; }
    bool byte(std::size_t& value) {
        if (at_ >= bytes_.size()) return false;
        value = bytes_[at_++];
        return true;
    }
    std::size_t left() const { return bytes_.size() - at_; }

private:
    std::span<const std::uint8_t> bytes_;
    std::size_t at_ = 0;
};

void put_varint(std::vector<std::uint8_t>& out, std::uint64_t value) {
    do {
        const std::uint8_t low = value & 0x7F;
        value >>= 7;
        out.push_back(value ? low | 0x80 : low);
    } while (value);
}

template <std::size_t N>
void put(std::vector<std::uint8_t>& out, const std::array<std::uint8_t, N>& bytes) {
    out.insert(out.end(), bytes.begin(), bytes.end());
}

std::vector<std::uint8_t> wrap(const std::vector<std::uint8_t>& inner, std::uint64_t unix_seconds) {
    std::vector<std::uint8_t> result;
    put(result, kOuter);
    put_varint(result, unix_seconds);
    put(result, kData);
    result.push_back(static_cast<std::uint8_t>(inner.size()));
    result.insert(result.end(), inner.begin(), inner.end());
    put(result, kEnd);
    return result;
}

// Windows keeps the time of a change in whole seconds and goes by it: of two within the same
// second the later one has to look later, or it can be passed over.
std::uint64_t later_than(std::span<const std::uint8_t> blob, std::uint64_t unix_seconds) {
    Reader read(blob);
    std::uint64_t before = 0;
    if (!read.take(kOuter) || !read.varint(&before)) return unix_seconds;
    return std::max(unix_seconds, before + 1);
}

struct Strength {
    std::size_t inner = 0, from = 0, to = 0, end = 0;  // where the temperature stands, or would
    int percent = kUsualStrength;
};

std::optional<Strength> read_strength(std::span<const std::uint8_t> blob) {
    Reader read(blob);
    std::size_t length = 0, ignored = 0;
    if (!read.take(kOuter) || !read.varint() || !read.take(kData) || !read.byte(length)) return std::nullopt;
    Strength found;
    found.inner = read.at();
    if (length >= 0x78 || read.left() != length + kEnd.size() || !read.take(kInner)) return std::nullopt;
    read.take(kScheduled);
    if (read.take(kOwnHours) && !read.byte(ignored)) return std::nullopt;
    if (!read.take(kFrom) || !read.time() || !read.take(kUntil) || !read.time()) return std::nullopt;
    found.from = read.at();
    if (read.take(kKelvin)) {
        std::uint64_t twice = 0;  // signed numbers are kept doubled, so that small negative ones stay short
        if (!read.varint(&twice) || twice % 2 || twice < 2 * 1200 || twice > 2 * kCoolest) return std::nullopt;
        found.percent = (kCoolest - static_cast<int>(twice / 2) + kKelvinPerPercent / 2) / kKelvinPerPercent;
    }
    found.to = read.at();
    std::size_t end = 1;
    if (!read.take(kSunset) || !read.time() || !read.take(kSunrise) || !read.time() || !read.byte(end) || end) return std::nullopt;
    found.end = read.at();
    if (!read.take(kEnd) || read.left()) return std::nullopt;
    return found;
}

}  // namespace

std::optional<int> night_strength(std::span<const std::uint8_t> blob) {
    const auto found = read_strength(blob);
    return found ? std::optional(found->percent) : std::nullopt;
}

std::optional<std::vector<std::uint8_t>> with_night_strength(std::span<const std::uint8_t> blob, int percent,
                                                             std::uint64_t unix_seconds) {
    const auto found = read_strength(blob);
    if (!found) return std::nullopt;
    const auto part = [&](std::size_t from, std::size_t to) { return blob.subspan(from, to - from); };
    const auto before = part(found->inner, found->from), after = part(found->to, found->end);
    std::vector<std::uint8_t> inner(before.begin(), before.end());
    put(inner, kKelvin);
    put_varint(inner, 2ull * static_cast<unsigned>(kCoolest - kKelvinPerPercent * std::clamp(percent, 0, 100)));
    inner.insert(inner.end(), after.begin(), after.end());
    return wrap(inner, later_than(blob, unix_seconds));
}

std::optional<bool> night_light_on(std::span<const std::uint8_t> blob) {
    Reader read(blob);
    std::size_t length = 0;
    if (!read.take(kOuter) || !read.varint() || !read.take(kData) || !read.byte(length)) return std::nullopt;
    if (length >= 0x80 || read.left() != length + kEnd.size() || !read.take(kInner)) return std::nullopt;
    const bool on = read.take(kOn);
    read.take(kByHand);
    std::size_t end = 0;
    if (!read.take(kChanged) || !read.varint() || !read.byte(end) || end != 0 || !read.take(kEnd) || read.left()) {
        return std::nullopt;
    }
    return on;
}

std::optional<std::vector<std::uint8_t>> with_night_light(std::span<const std::uint8_t> blob, bool on,
                                                          std::uint64_t unix_seconds, std::uint64_t file_time) {
    if (!night_light_on(blob)) return std::nullopt;
    std::vector<std::uint8_t> inner;
    put(inner, kInner);
    if (on) put(inner, kOn);
    put(inner, kByHand);
    put(inner, kChanged);
    put_varint(inner, file_time);
    inner.push_back(0);

    return wrap(inner, later_than(blob, unix_seconds));
}

}  // namespace monilux
