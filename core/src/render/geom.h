// Small geometry helpers shared by render, costumes and layouts.
#pragma once

#include <cmath>

namespace grwave {

struct Rect {
    float x, y, w, h;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    float cx() const { return x + 0.5f * w; }
    float cy() const { return y + 0.5f * h; }
    Rect inset(float dx, float dy) const { return Rect{x + dx, y + dy, w - 2 * dx, h - 2 * dy}; }
};

constexpr float kPi = 3.14159265f;
constexpr float kTau = 6.28318531f;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float minf(float a, float b) { return a < b ? a : b; }
inline float maxf(float a, float b) { return a > b ? a : b; }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth01(float t) {
    t = clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}
// NaN-safe 0..1 clamp: NaN -> 0.
inline float unit(float v) { return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; }

inline Rect intersect(Rect a, Rect b) {
    const float x0 = maxf(a.x, b.x), y0 = maxf(a.y, b.y);
    const float x1 = minf(a.right(), b.right()), y1 = minf(a.bottom(), b.bottom());
    return Rect{x0, y0, maxf(0.0f, x1 - x0), maxf(0.0f, y1 - y0)};
}

// Deterministic hash -> 0..1, used for static patterns (no global RNG state).
inline float hash01(unsigned v) {
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    v ^= v >> 16;
    return static_cast<float>(v & 0xFFFFFFu) / 16777215.0f;
}

// Display-only level remap (adapted from the author's prior MIT project, see README Provenance):
// a noise floor then gamma 1.5, so quiet passages read quiet and mastered music still swings.
// Used for meter widths drawn against a fixed scale; the data itself is never changed.
inline float display_level(float v, float floor = 0.3f) {
    const float y = (unit(v) - floor) / (1.0f - floor);
    return y <= 0.0f ? 0.0f : (y >= 1.0f ? 1.0f : y * std::sqrt(y));
}

}  // namespace grwave
