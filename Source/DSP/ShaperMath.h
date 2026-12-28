#pragma once

#include <algorithm>
#include <cmath>

// The maths of one clipper half, shared by the audio engine and by the UI curve
// drawing, so what you see is exactly what the DSP does.
//
// Each half (positive peaks / negative peaks) has three controls:
//
//   Ceiling   The most the output of this half can ever reach (dB).
//   Hardness  How sharp the corner is where the signal meets the ceiling.
//             0% = very rounded, 100% = a hard brick wall.
//   Shape     0%   = soft, tanh-like saturation
//             50%  = a plain clip (the corner is set by Hardness)
//             100% = gentle foldback: past the ceiling the output dips back down
//
// The output of a half never exceeds its ceiling.

namespace shear
{
struct HalfParams
{
    float c = 1.0f;       // ceiling, linear
    float invC = 1.0f;
    float w2 = 0.0f;      // knee width, squared
    float delta = 0.0f;   // offset that makes the knee curve pass through zero
    float scale = 1.0f;   // scale that makes the curve approach exactly c
    float soft = 0.0f;    // 0..1  blend towards a tanh curve
    float fold = 0.0f;    // 0..0.85  foldback depth
    float foldK = 0.0f;
    float foldW2 = 0.0f;
};

inline HalfParams makeHalf (float ceilingDb, float hardnessPercent, float shapePercent) noexcept
{
    HalfParams p;
    p.c = std::pow (10.0f, ceilingDb * 0.05f);
    p.invC = 1.0f / p.c;

    const float h = std::clamp (hardnessPercent * 0.01f, 0.0f, 1.0f);
    const float s = std::clamp (shapePercent * 0.01f, 0.0f, 1.0f);

    const float w = p.c * 0.6f * std::pow (1.0f - h, 1.5f);
    p.w2 = w * w;
    p.delta = 0.5f * (std::sqrt (p.c * p.c + p.w2) - p.c);
    p.scale = p.c / (p.c + p.delta);

    p.soft = std::clamp (1.0f - s * 2.0f, 0.0f, 1.0f);
    p.fold = std::clamp ((s - 0.5f) * 2.0f, 0.0f, 1.0f) * 0.85f;
    p.foldK = 1.5707963f / (1.2f * p.c);
    p.foldW2 = 0.01f * p.c * p.c;
    return p;
}

// Cheap tanh look-alike, exact at 0 and saturating cleanly at +-3.  Input must be >= 0.
inline float fastTanhPositive (float x) noexcept
{
    x = std::min (x, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

// Shapes a positive magnitude `a`.
inline float shapeMagnitude (float a, const HalfParams& p) noexcept
{
    const float d = a - p.c;

    // smooth "min(a, ceiling)": the corner width comes from Hardness
    float y = (0.5f * (a + p.c - std::sqrt (d * d + p.w2)) + p.delta) * p.scale;

    if (p.soft > 0.0f)
    {
        const float ys = p.c * fastTanhPositive (a * p.invC);
        y += p.soft * (ys - y);
    }

    if (p.fold > 0.0f)
    {
        const float e = 0.5f * (d + std::sqrt (d * d + p.foldW2));   // smooth max(0, a - c)
        const float s = std::sin (p.foldK * e);
        y *= 1.0f - p.fold * s * s;
    }

    return y;
}

inline float shapeSigned (float v, const HalfParams& pos, const HalfParams& neg) noexcept
{
    return v >= 0.0f ? shapeMagnitude (v, pos) : -shapeMagnitude (-v, neg);
}

} // namespace shear
