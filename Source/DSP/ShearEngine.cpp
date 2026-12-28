#include "ShearEngine.h"

namespace shear
{
namespace
{
    constexpr float kReshapedThreshold = 0.012f;   // how much a sample must change to count as "shaped"
    constexpr float kControllerRate = 0.4f;        // loudness target: dB of drive per dB of error per second

    inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
}

ShearEngine::ShearEngine() = default;

void ShearEngine::prepare (double sr, int /*maxBlockSize*/)
{
    sampleRate = sr;
    analysis.sampleRate.store (sr);

    for (int f = 0; f < 2; ++f)
    {
        for (int k = 0; k < 4; ++k)
        {
            const auto type = f == 0 ? Oversampler::filterHalfBandFIREquiripple
                                     : Oversampler::filterHalfBandPolyphaseIIR;

            // useIntegerLatency = true: the oversampler adds a tiny fractional delay of its
            // own, so the latency is a whole number of samples and the dry path lines up exactly
            oversamplers[(size_t) f][(size_t) k] = std::make_unique<Oversampler> ((size_t) kMaxChannels,
                                                                                   (size_t) (k + 1),
                                                                                   type, true, true);
            oversamplers[(size_t) f][(size_t) k]->initProcessing ((size_t) kChunk);
        }
    }

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) kChunk, (juce::uint32) kMaxChannels };
    dryDelay.prepare (spec);

    const double ramp = 0.03;
    for (auto* s : { &posCeil, &posHard, &posShape, &negCeil, &negHard, &negShape, &biasSm, &mixSm })
        s->reset (sr, ramp);
    bypassSm.reset (sr, 0.02);
    driveSm.reset (sr, ramp);
    outSm.reset (sr, ramp);

    dcR = 1.0f - (float) (2.0 * 3.14159265358979 * 10.0 / sr);   // high pass at 10 Hz
    for (auto& k : kFilters)
        k.prepare (sr);

    activeFilter = activeFactor = -1;
    needsSnap = true;
    msIn = msOut = 0.0f;
    agPrev = agNext = 1.0f;
    lufsMs = 0.0f;
    wasIdle = false;
    reset();
}

void ShearEngine::reset()
{
    for (auto& f : oversamplers)
        for (auto& o : f)
            if (o != nullptr)
                o->reset();

    dryDelay.reset();
    resetStates();
}

void ShearEngine::resetStates()
{
    if (activeFilter >= 0)
        oversamplers[(size_t) activeFilter][(size_t) activeFactor]->reset();

    dcX1.fill (0.0f);
    dcY1.fill (0.0f);

    for (auto& k : kFilters)
        k.reset();
}

void ShearEngine::configure (int osIndex, bool linearPhase)
{
    const int f = linearPhase ? 0 : 1;
    const int k = juce::jlimit (0, 3, osIndex);

    if (f == activeFilter && k == activeFactor)
        return;

    activeFilter = f;
    activeFactor = k;

    auto& o = *oversamplers[(size_t) f][(size_t) k];
    o.reset();

    latencyInt = (int) std::lround (o.getLatencyInSamples());
    dryDelay.reset();
    dryDelay.setDelay ((float) latencyInt);
    latencyChanged.store (true);
}

void ShearEngine::process (juce::AudioBuffer<float>& buffer, const EngineParams& p)
{
    juce::ScopedNoDenormals noDenormals;

    configure (p.osIndex, p.linearPhase);

    const int numCh = juce::jmin (buffer.getNumChannels(), kMaxChannels);
    const int n = buffer.getNumSamples();

    if (numCh <= 0 || n <= 0)
        return;

    posCeil.setTargetValue (p.posCeilDb);   posHard.setTargetValue (p.posHard);   posShape.setTargetValue (p.posShape);
    negCeil.setTargetValue (p.negCeilDb);   negHard.setTargetValue (p.negHard);   negShape.setTargetValue (p.negShape);
    biasSm.setTargetValue (p.skew * 0.01f * kMaxBias);
    mixSm.setTargetValue (p.mix * 0.01f);
    outSm.setTargetValue (dbToGain (p.outputDb));
    bypassSm.setTargetValue (p.bypass ? 0.0f : 1.0f);

    if (p.loudnessTarget && ! loudWasOn)
        autoDriveDb = juce::jlimit (0.0f, 24.0f, p.driveDb);   // start from where the drive knob is

    loudWasOn = p.loudnessTarget;
    driveSm.setTargetValue (dbToGain (p.loudnessTarget ? autoDriveDb : p.driveDb));

    if (needsSnap)
    {
        for (auto* s : { &posCeil, &posHard, &posShape, &negCeil, &negHard, &negShape, &biasSm, &mixSm, &bypassSm })
            s->setCurrentAndTargetValue (s->getTargetValue());

        driveSm.setCurrentAndTargetValue (driveSm.getTargetValue());
        outSm.setCurrentAndTargetValue (outSm.getTargetValue());
        needsSnap = false;
    }

    int pos = 0;
    while (pos < n)
    {
        const int m = juce::jmin (kChunk, n - pos);
        processChunk (buffer, pos, m, numCh, p);
        pos += m;
    }
}

void ShearEngine::processChunk (juce::AudioBuffer<float>& buffer, int start, int m, int numCh, const EngineParams& p)
{
    // Fully bypassed: just delay the signal by the plugin's latency, so nothing shifts in time.
    if (! bypassSm.isSmoothing() && bypassSm.getTargetValue() <= 0.0f)
    {
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* d = buffer.getWritePointer (ch, start);

            for (int i = 0; i < m; ++i)
            {
                dryDelay.pushSample (ch, d[i]);
                d[i] = dryDelay.popSample (ch);
            }
        }

        wasIdle = true;
        return;
    }

    if (wasIdle)
    {
        resetStates();
        wasIdle = false;
    }

    // ---- per-sample control signals --------------------------------------------------------
    if (p.loudnessTarget)
        driveSm.setTargetValue (dbToGain (autoDriveDb));

    for (int i = 0; i < m; ++i)
    {
        drv[(size_t) i] = driveSm.getNextValue();
        bias[(size_t) i] = biasSm.getNextValue();
        outg[(size_t) i] = outSm.getNextValue();
        mixv[(size_t) i] = mixSm.getNextValue();
        byp[(size_t) i] = bypassSm.getNextValue();
    }

    const HalfParams hp = makeHalf (posCeil.skip (m), posHard.skip (m), posShape.skip (m));
    const HalfParams hn = makeHalf (negCeil.skip (m), negHard.skip (m), negShape.skip (m));

    // ---- input: keep a delayed dry copy, build the drive + skew signal --------------------------
    float inPeak = 0.0f;

    for (int ch = 0; ch < numCh; ++ch)
    {
        const float* in = buffer.getReadPointer (ch, start);
        float* dry = dryBuf.getWritePointer (ch);
        float* pre = preBuf.getWritePointer (ch);

        for (int i = 0; i < m; ++i)
        {
            const float x = in[i];
            inPeak = std::max (inPeak, std::abs (x));

            dryDelay.pushSample (ch, x);
            dry[i] = dryDelay.popSample (ch);
            pre[i] = x * drv[(size_t) i] + bias[(size_t) i];
        }
    }

    // ---- oversample, clip, downsample ----------------------------------------------------------
    auto& os = *oversamplers[(size_t) activeFilter][(size_t) activeFactor];

    juce::dsp::AudioBlock<float> block (preBuf.getArrayOfWritePointers(), (size_t) numCh, (size_t) m);
    auto up = os.processSamplesUp (juce::dsp::AudioBlock<const float> (block));

    int pSeen = 0, pShaped = 0, nSeen = 0, nShaped = 0;

    for (int ch = 0; ch < numCh; ++ch)
    {
        float* x = up.getChannelPointer ((size_t) ch);
        const int ns = (int) up.getNumSamples();

        for (int k = 0; k < ns; ++k)
        {
            const float v = x[k];
            const bool positive = v >= 0.0f;
            const float a = positive ? v : -v;
            const float y = shapeMagnitude (a, positive ? hp : hn);

            if (ch == 0)
            {
                const bool reshaped = (a - y) > kReshapedThreshold;
                if (positive) { ++pSeen; pShaped += reshaped ? 1 : 0; }
                else          { ++nSeen; nShaped += reshaped ? 1 : 0; }
            }

            x[k] = positive ? y : -y;
        }
    }

    os.processSamplesDown (block);

    // ---- everything after the clipper, sample by sample ---------------------------------------
    const bool useAutoGain = p.autoGain && ! p.loudnessTarget && ! p.delta;
    const float invM = 1.0f / (float) m;

    float sumIn = 0.0f, sumOut = 0.0f, loudPower = 0.0f;
    float peakV = 0.0f, peakY = 0.0f, outPeak = 0.0f;
    float liveIn = 0.0f, liveOut = 0.0f, liveAbs = 0.0f;

    for (int i = 0; i < m; ++i)
    {
        const float g = agPrev + (agNext - agPrev) * (float) (i + 1) * invM;

        for (int ch = 0; ch < numCh; ++ch)
        {
            const float y = preBuf.getReadPointer (ch)[i];
            const float d = dryBuf.getReadPointer (ch)[i];
            const float v = d * drv[(size_t) i] + bias[(size_t) i];   // what went into the clipper, time-aligned

            if (ch == 0)
            {
                scopeIn[(size_t) i] = v;
                scopeOut[(size_t) i] = y;

                if (std::abs (v) > liveAbs)
                {
                    liveAbs = std::abs (v);
                    liveIn = v;
                    liveOut = y;
                }
            }

            peakV = std::max (peakV, std::abs (v));
            peakY = std::max (peakY, std::abs (y));

            // DC blocker (always running, so switching it on never pops)
            const float dcOut = y - dcX1[(size_t) ch] + dcR * dcY1[(size_t) ch];
            dcX1[(size_t) ch] = y;
            dcY1[(size_t) ch] = dcOut;

            float w;

            if (p.delta)
            {
                w = v - y;                       // exactly what the clipper removed
            }
            else
            {
                w = p.dcFilter ? dcOut : y;
                sumOut += w * w;
                sumIn += d * d;

                if (useAutoGain)
                    w *= g;
            }

            w *= outg[(size_t) i];

            float res = p.delta ? w : d * (1.0f - mixv[(size_t) i]) + w * mixv[(size_t) i];
            res = d * (1.0f - byp[(size_t) i]) + res * byp[(size_t) i];

            outPeak = std::max (outPeak, std::abs (res));

            if (p.loudnessTarget)
            {
                const float kw = kFilters[(size_t) ch].process (res);
                loudPower += kw * kw;
            }

            buffer.getWritePointer (ch, start)[i] = res;
        }
    }

    // ---- auto gain: slow loudness comparison between dry input and clipped output ---------------
    {
        const float denom = (float) (m * numCh);
        const float alpha = 1.0f - std::exp (-(float) m / (0.3f * (float) sampleRate));

        if (! p.delta)
        {
            msIn += alpha * (sumIn / denom - msIn);
            msOut += alpha * (sumOut / denom - msOut);
        }

        agPrev = agNext;

        if (msOut > 1.0e-10f && msIn > 1.0e-10f)
            agNext = juce::jlimit (0.0631f, 15.85f, std::sqrt (msIn / msOut));   // +-24 dB
    }

    // ---- loudness target: measure output LUFS, steer the drive ------------------------------------
    if (p.loudnessTarget)
    {
        const float alpha = 1.0f - std::exp (-(float) m / (1.0f * (float) sampleRate));
        lufsMs += alpha * (loudPower / (float) m - lufsMs);

        const float lufs = -0.691f + 10.0f * std::log10 (std::max (lufsMs, 1.0e-12f));
        analysis.lufs.store (lufs, std::memory_order_relaxed);

        if (lufs > -70.0f)
        {
            const float err = p.targetLufs - lufs;
            autoDriveDb = juce::jlimit (0.0f, 24.0f, autoDriveDb + err * kControllerRate * (float) m / (float) sampleRate);
        }
    }
    else
    {
        lufsMs = 0.0f;
        analysis.lufs.store (-120.0f, std::memory_order_relaxed);
    }

    // ---- publish for the UI ----------------------------------------------------------------------
    analysis.ring.push (scopeIn.data(), scopeOut.data(), m);
    atomicMax (analysis.inPeak, inPeak);
    atomicMax (analysis.outPeak, outPeak);

    if (peakV > 1.0e-4f)
        atomicMin (analysis.grDb, std::min (0.0f, 20.0f * std::log10 (std::max (peakY, 1.0e-6f) / peakV)));

    analysis.liveIn.store (liveIn, std::memory_order_relaxed);
    analysis.liveOut.store (liveOut, std::memory_order_relaxed);
    analysis.autoDriveDb.store (autoDriveDb, std::memory_order_relaxed);

    posSeen += pSeen;  posReshaped += pShaped;
    negSeen += nSeen;  negReshaped += nShaped;
    statsWindow += m;

    if ((double) statsWindow >= 0.15 * sampleRate)
    {
        if (posSeen > 0) analysis.posShaped.store ((float) posReshaped / (float) posSeen, std::memory_order_relaxed);
        if (negSeen > 0) analysis.negShaped.store ((float) negReshaped / (float) negSeen, std::memory_order_relaxed);
        posSeen = posReshaped = negSeen = negReshaped = statsWindow = 0;
    }
}

} // namespace shear
