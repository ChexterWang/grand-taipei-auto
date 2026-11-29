#pragma once
#include <algorithm>
#include <cmath>

namespace gta::core {

inline float clamp01(float t) {
    return std::clamp(t, 0.0f, 1.0f);
}

inline float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float smoothstep(float edge0, float edge1, float x) {
    const float t = clamp01((x - edge0) / std::max(0.0001f, edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

inline float easeOutCubic(float t) {
    const float u = 1.0f - clamp01(t);
    return 1.0f - u * u * u;
}

inline float easeOutBack(float t) {
    const float x = clamp01(t);
    constexpr float c1 = 1.70158f;
    constexpr float c3 = c1 + 1.0f;
    const float u = x - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

} // namespace gta::core
