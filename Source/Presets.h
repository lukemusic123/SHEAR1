#pragma once

#include <array>

namespace shear
{
struct Preset
{
    const char* name;
    const char* tag;
    float posCeil, posHard, posShape;
    float negCeil, negHard, negShape;
    float skew, drive, output, mix;
};

inline const std::array<Preset, 9>& factoryPresets()
{
    static const std::array<Preset, 9> list { {
        //  name            tag        posCeil hard shape   negCeil hard shape  skew drive out    mix
        { "Warm Crush",    "DRUMS",    -4.7f,  82,  46,     -1.9f,  34,  12,    38,  5.5f, -0.5f, 100 },
        { "Init",          "UTILITY",   0.0f, 100,  50,      0.0f, 100,  50,     0,  0.0f,  0.0f, 100 },
        { "Kick Slam",     "DRUMS",    -3.0f,  90,  50,     -8.0f,  60,  40,    15,  9.0f, -1.0f, 100 },
        { "Snare Bite",    "DRUMS",    -6.0f,  70,  35,     -2.5f,  55,  50,    30,  7.0f, -1.0f, 100 },
        { "Tape Tilt",     "BUS",      -6.0f,  40,  30,     -3.0f,  20,  20,    25,  4.0f, -0.5f, 100 },
        { "Even Warmth",   "SYNTH",   -10.0f,  30,  20,    -10.0f,  30,  20,    60,  6.0f, -1.0f, 100 },
        { "Loud Master",   "MASTER",   -0.3f,  70,  48,     -0.3f,  70,  48,     0,  3.0f, -0.3f, 100 },
        { "Hard Wall",     "MASTER",   -1.0f, 100,  50,     -1.0f, 100,  50,     0,  6.0f, -1.0f, 100 },
        { "Fold Fuzz",     "FX",       -9.0f,  60,  80,     -6.0f,  50,  75,    20, 14.0f, -2.0f, 100 },
    } };
    return list;
}

} // namespace shear
