#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace shear
{
namespace id
{
    inline constexpr const char* posCeil = "posCeil";
    inline constexpr const char* posHard = "posHard";
    inline constexpr const char* posShape = "posShape";
    inline constexpr const char* negCeil = "negCeil";
    inline constexpr const char* negHard = "negHard";
    inline constexpr const char* negShape = "negShape";
    inline constexpr const char* skew = "skew";
    inline constexpr const char* drive = "drive";
    inline constexpr const char* output = "output";
    inline constexpr const char* mix = "mix";
    inline constexpr const char* delta = "delta";
    inline constexpr const char* autoGain = "autoGain";
    inline constexpr const char* dcFilter = "dcFilter";
    inline constexpr const char* loudTarget = "loudTarget";
    inline constexpr const char* targetLufs = "targetLufs";
    inline constexpr const char* oversampling = "oversampling";
    inline constexpr const char* linearPhase = "linearPhase";
    inline constexpr const char* bypass = "bypass";
}

namespace defaults
{
    constexpr float posCeil = -4.7f, posHard = 82.0f, posShape = 46.0f;
    constexpr float negCeil = -1.9f, negHard = 34.0f, negShape = 12.0f;
    constexpr float skew = 38.0f, drive = 5.5f, output = -0.5f, mix = 100.0f;
    constexpr float targetLufs = -8.0f;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto pid = [] (const char* name) { return ParameterID { name, 1 }; };

    auto dbAttr = AudioParameterFloatAttributes()
                      .withLabel ("dB")
                      .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; });

    auto pctAttr = AudioParameterFloatAttributes()
                       .withLabel ("%")
                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });

    auto skewAttr = AudioParameterFloatAttributes()
                        .withLabel ("%")
                        .withStringFromValueFunction ([] (float v, int) { return (v > 0.0f ? "+" : "") + String (roundToInt (v)) + " %"; });

    auto lufsAttr = AudioParameterFloatAttributes()
                        .withLabel ("LUFS")
                        .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " LUFS"; });

    auto addFloat = [&] (const char* id, const char* name, float lo, float hi, float step, float def, const AudioParameterFloatAttributes& a)
    {
        p.push_back (std::make_unique<AudioParameterFloat> (pid (id), name, NormalisableRange<float> (lo, hi, step), def, a));
    };

    auto addBool = [&] (const char* id, const char* name, bool def)
    {
        p.push_back (std::make_unique<AudioParameterBool> (pid (id), name, def));
    };

    addFloat (id::posCeil,  "Positive Ceiling",  -24.0f, 0.0f, 0.1f, defaults::posCeil,  dbAttr);
    addFloat (id::posHard,  "Positive Hardness",   0.0f, 100.0f, 0.1f, defaults::posHard,  pctAttr);
    addFloat (id::posShape, "Positive Shape",      0.0f, 100.0f, 0.1f, defaults::posShape, pctAttr);
    addFloat (id::negCeil,  "Negative Ceiling",  -24.0f, 0.0f, 0.1f, defaults::negCeil,  dbAttr);
    addFloat (id::negHard,  "Negative Hardness",   0.0f, 100.0f, 0.1f, defaults::negHard,  pctAttr);
    addFloat (id::negShape, "Negative Shape",      0.0f, 100.0f, 0.1f, defaults::negShape, pctAttr);
    addFloat (id::skew,     "Skew",             -100.0f, 100.0f, 0.1f, defaults::skew,     skewAttr);
    addFloat (id::drive,    "Drive",               0.0f, 24.0f, 0.1f, defaults::drive,    dbAttr);
    addFloat (id::output,   "Output",            -24.0f, 0.0f, 0.1f, defaults::output,   dbAttr);
    addFloat (id::mix,      "Mix",                 0.0f, 100.0f, 0.1f, defaults::mix,      pctAttr);

    addBool (id::delta,      "Delta Listen", false);
    addBool (id::autoGain,   "Auto Gain", true);
    addBool (id::dcFilter,   "DC Filter", true);
    addBool (id::loudTarget, "Loudness Target", false);
    addFloat (id::targetLufs, "Target Loudness", -24.0f, -4.0f, 0.1f, defaults::targetLufs, lufsAttr);

    p.push_back (std::make_unique<AudioParameterChoice> (pid (id::oversampling), "Oversampling",
                                                         StringArray { "2x", "4x", "8x", "16x" }, 1));
    addBool (id::linearPhase, "Linear Phase", true);
    addBool (id::bypass, "Bypass", false);

    return { p.begin(), p.end() };
}

} // namespace shear
