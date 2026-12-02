// Small scalar DSP building blocks (no SIMD intrinsics, no -march flags).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ck
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
inline double noteHz (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }

// Coefficient for an exponential segment that falls ~-40 dB in `ms`.
inline float expCoef (double fs, double ms) { return (float) std::exp (-4.6 / std::max (1.0, ms * 0.001 * fs)); }

inline float fastTanh (float x)
{
    x = std::clamp (x, -4.5f, 4.5f);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

struct OnePole
{
    float a = 0, z = 0;
    void setHz (double fs, double hz) { a = (float) std::exp (-kTwoPi * std::min (hz, fs * 0.49) / fs); }
    float lp (float x) { z = x + a * (z - x); return z; }
    float hp (float x) { return x - lp (x); }
};

// Small deterministic RNG.
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    explicit Rng (uint32_t seed = 0x9E3779B9u) : s (seed ? seed : 1u) {}
    float bi() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) ((double) s * (2.0 / 4294967296.0) - 1.0); }
    float uni() { return 0.5f * (bi() + 1.0f); }
};

// Phase delay (samples) at angular frequency w of the two-tap loop filter (1 - S) + S z^-1.
inline double twoTapDelay (double S, double w)
{
    if (w <= 1.0e-9) return S;
    return std::atan2 (S * std::sin (w), (1.0 - S) + S * std::cos (w)) / w;
}

// Phase delay (samples) at w of the one-pole loss filter (1 - b) / (1 - b z^-1).
inline double onePoleDelay (double b, double w)
{
    if (w <= 1.0e-9) return b / (1.0 - b);
    return std::atan2 (b * std::sin (w), 1.0 - b * std::cos (w)) / w;
}

// Phase delay (samples) at w of the first-order allpass (a + z^-1) / (1 + a z^-1).
inline double allpassDelay (double a, double w)
{
    if (w <= 1.0e-9) return (1.0 - a) / (1.0 + a);
    const double ph = std::atan2 (-std::sin (w), a + std::cos (w)) - std::atan2 (-a * std::sin (w), 1.0 + a * std::cos (w));
    return -ph / w;
}
} // namespace ck
