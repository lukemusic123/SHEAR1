#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <memory>

#include "Analysis.h"
#include "KWeighting.h"
#include "ShaperMath.h"

namespace shear
{
// Everything the DSP needs to know, as plain numbers.
struct EngineParams
{
    float posCeilDb = -4.7f, posHard = 82.0f, posShape = 46.0f;   // hardness / shape in percent
    float negCeilDb = -1.9f, negHard = 34.0f, negShape = 12.0f;
    float skew = 38.0f;           // -100..+100 %
    float driveDb = 5.5f;         // 0..24
    float outputDb = -0.5f;       // -24..0
    float mix = 100.0f;           // percent

    bool delta = false;           // listen to what the clipper removes
    bool autoGain = true;         // match output loudness to input loudness
    bool dcFilter = true;         // remove the DC that the skew control creates
    bool loudnessTarget = false;  // drive is chosen automatically to reach targetLufs
    bool bypass = false;
    float targetLufs = -8.0f;

    int osIndex = 1;              // 0..3  ->  2x, 4x, 8x, 16x
    bool linearPhase = true;      // linear phase FIR (more latency) or low latency IIR
};

// The whole signal chain.  No GUI code in here, so it can be tested headlessly.
//
//   input -> drive + skew -> oversample -> asymmetric clipper -> downsample
//         -> DC filter -> auto gain -> output gain -> dry/wet mix -> bypass fade
class ShearEngine
{
public:
    ShearEngine();

    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    // Picks the oversampling configuration.  Safe to call from the audio thread.
    void configure (int osIndex, bool linearPhase);

    // Processes in place.  Mono or stereo.
    void process (juce::AudioBuffer<float>& buffer, const EngineParams& params);

    int getLatencySamples() const noexcept { return latencyInt; }
    bool consumeLatencyChange() noexcept { return latencyChanged.exchange (false); }

    Analysis& getAnalysis() noexcept { return analysis; }

    static constexpr int kChunk = 64;
    static constexpr int kMaxChannels = 2;
    static constexpr float kMaxBias = 0.25f;     // skew of 100% adds this much DC before the clipper

private:
    using Oversampler = juce::dsp::Oversampling<float>;
    using DryDelay = juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None>;

    void processChunk (juce::AudioBuffer<float>& buffer, int start, int count, int numCh, const EngineParams& p);
    void resetStates();

    double sampleRate = 48000.0;
    Analysis analysis;

    // oversampling: [0] = linear phase FIR, [1] = low latency IIR, each at 2x, 4x, 8x, 16x
    std::array<std::array<std::unique_ptr<Oversampler>, 4>, 2> oversamplers;
    int activeFilter = -1, activeFactor = -1;
    int latencyInt = 0;
    std::atomic<bool> latencyChanged { false };

    DryDelay dryDelay { 4096 };

    // smoothed controls
    using Smoothed = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>;
    using SmoothedMul = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative>;
    Smoothed posCeil, posHard, posShape, negCeil, negHard, negShape;
    Smoothed biasSm, mixSm, bypassSm;
    SmoothedMul driveSm, outSm;
    bool needsSnap = true;

    // scratch
    juce::AudioBuffer<float> preBuf { kMaxChannels, kChunk };
    juce::AudioBuffer<float> dryBuf { kMaxChannels, kChunk };
    std::array<float, kChunk> drv {}, bias {}, outg {}, mixv {}, byp {}, scopeIn {}, scopeOut {};

    // DC blocker
    std::array<float, kMaxChannels> dcX1 {}, dcY1 {};
    float dcR = 0.999f;

    // auto gain
    float msIn = 0.0f, msOut = 0.0f, agPrev = 1.0f, agNext = 1.0f;

    // loudness target
    std::array<KWeighting, kMaxChannels> kFilters;
    float lufsMs = 0.0f;
    float autoDriveDb = 0.0f;
    bool loudWasOn = false;

    // shaped-sample statistics
    int posSeen = 0, posReshaped = 0, negSeen = 0, negReshaped = 0, statsWindow = 0;

    bool wasIdle = false;
};

} // namespace shear
