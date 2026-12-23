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

class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    template <std::size_t N>
    bool take(const std::array<std::uint8_t, N>& expected) {
        if (bytes_.size() - at_ < N || !std::equal(expected.begin(), expected.end(), bytes_.begin() + at_)) return false;
        at_ += N;
        return true;
    }
    bool varint() {
        for (int i = 0; i < 10 && at_ < bytes_.size(); ++i) {
            if (!(bytes_[at_++] & 0x80)) return true;
        }
        return false;
    }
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

}  // namespace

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

    std::vector<std::uint8_t> result;
    put(result, kOuter);
    put_varint(result, unix_seconds);
    put(result, kData);
    result.push_back(static_cast<std::uint8_t>(inner.size()));
    result.insert(result.end(), inner.begin(), inner.end());
    put(result, kEnd);
    return result;
}

}  // namespace monilux
