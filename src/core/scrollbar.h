#pragma once

#include <algorithm>

namespace monilux {

inline constexpr float kShortestThumb = 32;

// The part of a track that stands for what is on screen.
struct Thumb {
    float top = 0, length = 0;
};

inline Thumb scroll_thumb(float track_top, float track_length, float visible, float content, float scroll) {
    if (content <= visible || content <= 0) return {track_top, track_length};
    const float length = std::min(track_length, std::max(kShortestThumb, track_length * visible / content));
    const float at = std::clamp(scroll / (content - visible), 0.0f, 1.0f);
    return {track_top + (track_length - length) * at, length};
}

// The scroll position that puts the thumb's top at `thumb_top`, inside its limits.
inline float scroll_for_thumb(float thumb_top, float track_top, float track_length, float visible, float content) {
    const float free = track_length - scroll_thumb(track_top, track_length, visible, content, 0).length;
    if (content <= visible || free <= 0) return 0;
    return std::clamp((thumb_top - track_top) / free, 0.0f, 1.0f) * (content - visible);
}

}  // namespace monilux
