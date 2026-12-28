#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>

// Data that the audio thread publishes for the UI.  Everything here is lock-free:
// the audio thread only ever writes, the UI thread only ever reads.

namespace shear
{
inline void atomicMax (std::atomic<float>& a, float v) noexcept
{
    float cur = a.load (std::memory_order_relaxed);
    while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
}

inline void atomicMin (std::atomic<float>& a, float v) noexcept
{
    float cur = a.load (std::memory_order_relaxed);
    while (v < cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
}

// Ring buffer of (signal going into the clipper, signal coming out of it), channel 0.
class ScopeRing
{
public:
    // The sample storage lives on the heap: it is half a megabyte, which would overflow
    // Windows' 1 MB default stack when an engine is created as a local variable.
    ScopeRing() : inData (new std::atomic<float>[size]), outData (new std::atomic<float>[size])
    {
        for (uint32_t i = 0; i < size; ++i)
        {
            inData[i].store (0.0f, std::memory_order_relaxed);
            outData[i].store (0.0f, std::memory_order_relaxed);
        }
    }

    static constexpr uint32_t size = 1u << 16;
    static constexpr uint32_t mask = size - 1;
    static constexpr int maxReadable = (int) size - 4096;

    void push (const float* in, const float* out, int n) noexcept
    {
        uint32_t h = head.load (std::memory_order_relaxed);

        for (int i = 0; i < n; ++i, ++h)
        {
            inData[h & mask].store (in[i], std::memory_order_relaxed);
            outData[h & mask].store (out[i], std::memory_order_relaxed);
        }

        head.store (h, std::memory_order_release);
    }

    // Copies the latest `count` samples, oldest first.  count must be <= maxReadable.
    void copyLatest (float* inDst, float* outDst, int count) const noexcept
    {
        count = std::min (count, maxReadable);
        const uint32_t h = head.load (std::memory_order_acquire);
        uint32_t s = h - (uint32_t) count;

        for (int i = 0; i < count; ++i, ++s)
        {
            inDst[i] = inData[s & mask].load (std::memory_order_relaxed);
            outDst[i] = outData[s & mask].load (std::memory_order_relaxed);
        }
    }

    uint32_t getHead() const noexcept { return head.load (std::memory_order_acquire); }

private:
    std::unique_ptr<std::atomic<float>[]> inData, outData;
    std::atomic<uint32_t> head { 0 };
};

struct Analysis
{
    ScopeRing ring;

    // "peak since last read" values: the UI resets them to 0 (or 0 dB for grDb) after reading
    std::atomic<float> inPeak { 0.0f };     // linear
    std::atomic<float> outPeak { 0.0f };    // linear
    std::atomic<float> grDb { 0.0f };       // most gain reduction seen, <= 0

    std::atomic<float> posShaped { 0.0f };  // 0..1 share of positive samples that were reshaped
    std::atomic<float> negShaped { 0.0f };

    std::atomic<float> liveIn { 0.0f };     // the loudest sample of the latest chunk, in and out
    std::atomic<float> liveOut { 0.0f };

    std::atomic<float> lufs { -120.0f };    // measured output loudness (Loudness Target mode)
    std::atomic<float> autoDriveDb { 0.0f };// drive chosen by Loudness Target mode
    std::atomic<double> sampleRate { 48000.0 };
};

} // namespace shear
