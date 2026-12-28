// Headless checks for the Shear DSP engine.  No audio hardware, no GUI.
//
//   cmake --build build --target ShearTests
//   ./build/ShearTests

#ifdef _WIN32
 #define NOMINMAX
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#endif

#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "DSP/ShearEngine.h"

using namespace shear;

namespace
{
int failures = 0;
int checks = 0;

void check (bool ok, const std::string& what)
{
    ++checks;
    if (! ok)
        ++failures;
    std::printf ("  [%s] %s\n", ok ? "pass" : "FAIL", what.c_str());
}

constexpr double kFs = 48000.0;

struct Signal
{
    std::vector<float> l, r;
};

// Runs a signal through an engine in awkward block sizes, to exercise the chunking.
Signal run (ShearEngine& engine, const EngineParams& p, const Signal& in)
{
    static const int sizes[] = { 512, 37, 1000, 64, 129, 480 };
    Signal out;
    out.l.resize (in.l.size());
    out.r.resize (in.l.size());

    juce::AudioBuffer<float> buf (2, 1024);
    size_t pos = 0;
    int si = 0;

    while (pos < in.l.size())
    {
        const int n = (int) std::min<size_t> ((size_t) sizes[si++ % 6], in.l.size() - pos);
        buf.setSize (2, n, false, false, true);

        for (int i = 0; i < n; ++i)
        {
            buf.setSample (0, i, in.l[pos + (size_t) i]);
            buf.setSample (1, i, in.r.empty() ? in.l[pos + (size_t) i] : in.r[pos + (size_t) i]);
        }

        engine.process (buf, p);

        for (int i = 0; i < n; ++i)
        {
            out.l[pos + (size_t) i] = buf.getSample (0, i);
            out.r[pos + (size_t) i] = buf.getSample (1, i);
        }

        pos += (size_t) n;
    }

    return out;
}

Signal sine (double freq, double amp, size_t n)
{
    Signal s;
    s.l.resize (n);
    for (size_t i = 0; i < n; ++i)
        s.l[i] = (float) (amp * std::sin (2.0 * 3.14159265358979 * freq * (double) i / kFs));
    return s;
}

Signal noise (double rms, size_t n, unsigned seed = 1)
{
    std::mt19937 rng (seed);
    std::normal_distribution<float> dist (0.0f, (float) rms);
    Signal s;
    s.l.resize (n);
    s.r.resize (n);
    for (size_t i = 0; i < n; ++i) { s.l[i] = dist (rng); s.r[i] = dist (rng); }
    return s;
}

EngineParams neutral()
{
    EngineParams p;
    p.posCeilDb = 0.0f; p.negCeilDb = 0.0f;
    p.posHard = 100.0f; p.negHard = 100.0f;
    p.posShape = 50.0f; p.negShape = 50.0f;
    p.skew = 0.0f; p.driveDb = 0.0f; p.outputDb = 0.0f; p.mix = 100.0f;
    p.autoGain = false; p.dcFilter = false; p.delta = false;
    p.loudnessTarget = false; p.bypass = false;
    p.osIndex = 1; p.linearPhase = true;
    return p;
}

// Magnitude spectrum in dB of the last 16384 samples (Hann window)
std::vector<float> spectrumDb (const std::vector<float>& x)
{
    constexpr int order = 14, N = 1 << order;
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> window ((size_t) N, juce::dsp::WindowingFunction<float>::hann);

    std::vector<float> data ((size_t) N * 2, 0.0f);
    std::copy (x.end() - N, x.end(), data.begin());
    window.multiplyWithWindowingTable (data.data(), (size_t) N);
    fft.performFrequencyOnlyForwardTransform (data.data(), true);

    std::vector<float> db ((size_t) N / 2 + 1);
    for (size_t i = 0; i < db.size(); ++i)
        db[i] = 20.0f * std::log10 (std::max (data[i] * 4.0f / (float) N, 1.0e-9f));   // dB full scale amplitude
    return db;
}

int binFor (double hz) { return (int) std::lround (hz / kFs * 16384.0); }

float peakNear (const std::vector<float>& db, double hz, int width = 3)
{
    const int b = binFor (hz);
    float m = -200.0f;
    for (int i = std::max (0, b - width); i <= std::min ((int) db.size() - 1, b + width); ++i)
        m = std::max (m, db[(size_t) i]);
    return m;
}

float rms (const std::vector<float>& x, size_t from)
{
    double s = 0.0;
    for (size_t i = from; i < x.size(); ++i) s += (double) x[i] * x[i];
    return (float) std::sqrt (s / (double) (x.size() - from));
}

size_t peakIndex (const std::vector<float>& x)
{
    size_t idx = 0;
    for (size_t i = 0; i < x.size(); ++i)
        if (std::abs (x[i]) > std::abs (x[idx])) idx = i;
    return idx;
}

bool allFinite (const Signal& s, float limit)
{
    for (auto v : s.l) if (! std::isfinite (v) || std::abs (v) > limit) return false;
    for (auto v : s.r) if (! std::isfinite (v) || std::abs (v) > limit) return false;
    return true;
}

// ---------------------------------------------------------------------------------------------

void testShaperMath()
{
    std::printf ("\nShaper maths\n");

    bool bounded = true, monotonicHard = true, zeroAtZero = true;
    float worstOvershoot = 0.0f;

    for (float h : { 0.0f, 30.0f, 60.0f, 100.0f })
    {
        for (float s : { 0.0f, 25.0f, 50.0f, 75.0f, 100.0f })
        {
            for (float cdb : { -24.0f, -12.0f, -4.7f, 0.0f })
            {
                const auto p = makeHalf (cdb, h, s);
                if (std::abs (shapeMagnitude (0.0f, p)) > 1.0e-6f) zeroAtZero = false;

                float prev = 0.0f;
                for (int i = 0; i <= 4000; ++i)
                {
                    const float a = (float) i * 0.005f;   // 0 .. 20
                    const float y = shapeMagnitude (a, p);
                    worstOvershoot = std::max (worstOvershoot, y / p.c);
                    if (y > p.c * 1.0001f || y < -1.0e-4f) bounded = false;
                    if (std::abs (s - 50.0f) < 0.01f && y + 1.0e-5f < prev) monotonicHard = false;   // a plain clip never goes backwards
                    prev = y;
                }
            }
        }
    }

    check (zeroAtZero, "silence stays silence for every setting");
    check (bounded, "output never exceeds the ceiling (worst " + std::to_string (worstOvershoot) + " x ceiling)");
    check (monotonicHard, "shape 50% is a plain clip: output never decreases as input rises");

    const auto hard = makeHalf (-6.0f, 100.0f, 50.0f);
    check (std::abs (shapeMagnitude (0.2f, hard) - 0.2f) < 1.0e-6f, "100% hardness passes signals below the ceiling untouched");
    check (std::abs (shapeMagnitude (5.0f, hard) - hard.c) < 1.0e-6f, "100% hardness is a brick wall at the ceiling");

    const auto fold = makeHalf (-6.0f, 100.0f, 100.0f);
    check (shapeMagnitude (hard.c * 2.0f, fold) < fold.c * 0.9f, "shape 100% folds back below the ceiling");
}

void testLatencyAndAlignment()
{
    std::printf ("\nLatency and dry/wet alignment\n");

    for (bool linear : { true, false })
    {
        for (int os = 0; os < 4; ++os)
        {
            ShearEngine e;
            e.prepare (kFs, 512);
            auto p = neutral();
            p.osIndex = os;
            p.linearPhase = linear;
            e.configure (os, linear);

            Signal imp;
            imp.l.assign (4096, 0.0f);
            imp.l[200] = 0.1f;

            p.mix = 100.0f;
            const auto wet = run (e, p, imp);

            ShearEngine e2;
            e2.prepare (kFs, 512);
            p.mix = 0.0f;
            const auto dry = run (e2, p, imp);

            const size_t wi = peakIndex (wet.l), di = peakIndex (dry.l);
            const int lat = e.getLatencySamples();
            const bool ok = (int) di == 200 + lat && std::abs ((int) wi - (int) di) <= (linear ? 0 : 1);

            char buf[200];
            std::snprintf (buf, sizeof buf, "%s %dx: latency %d samples, dry peak at +%d, wet peak at +%d, wet amplitude %.4f",
                           linear ? "linear phase" : "low latency ", 1 << (os + 1), lat,
                           (int) di - 200, (int) wi - 200, std::abs (wet.l[wi]));
            check (ok, buf);
        }
    }
}

void testCeilingsAndAsymmetry()
{
    std::printf ("\nCeilings and harmonics\n");

    const double f0 = 300.0 * kFs / 16384.0;        // lands exactly on an FFT bin
    const size_t n = 48000;

    {   // asymmetric ceilings: output peaks sit at (or very slightly above) the two ceilings.
        // The small overshoot is normal: removing the frequencies above Nyquist from a flat-topped
        // wave makes it ring a little (Gibbs effect), exactly as in any oversampled clipper.
        const float cp = std::pow (10.0f, -6.0f / 20.0f), cn = std::pow (10.0f, -3.0f / 20.0f);
        float worstOver = 0.0f;

        for (int os = 0; os < 4; ++os)
        {
            ShearEngine e;
            e.prepare (kFs, 512);
            auto p = neutral();
            p.posCeilDb = -6.0f; p.negCeilDb = -3.0f; p.driveDb = 12.0f; p.osIndex = os;

            const auto out = run (e, p, sine (f0, 1.0, n));
            float mx = 0, mn = 0;
            for (size_t i = 24000; i < n; ++i) { mx = std::max (mx, out.l[i]); mn = std::min (mn, out.l[i]); }

            const float overP = 20.0f * std::log10 (mx / cp), overN = 20.0f * std::log10 (-mn / cn);
            worstOver = std::max ({ worstOver, overP, overN });

            char buf[200];
            std::snprintf (buf, sizeof buf, "%dx: positive peaks %.3f (ceiling %.3f, %+.2f dB), negative %.3f (ceiling %.3f, %+.2f dB)",
                           1 << (os + 1), mx, cp, overP, -mn, cn, overN);
            check (overP > -1.0f && overP < 1.5f && overN > -1.0f && overN < 1.5f, buf);
        }
    }

    {   // symmetric settings: only odd harmonics
        ShearEngine e;
        e.prepare (kFs, 512);
        auto p = neutral();
        p.posCeilDb = p.negCeilDb = -6.0f; p.driveDb = 12.0f;

        const auto db = spectrumDb (run (e, p, sine (f0, 1.0, n)).l);
        const float h1 = peakNear (db, f0), h2 = peakNear (db, 2 * f0), h3 = peakNear (db, 3 * f0);
        char buf[200];
        std::snprintf (buf, sizeof buf, "symmetric: 2nd harmonic %.1f dB, 3rd harmonic %.1f dB (fundamental %.1f dB)", h2, h3, h1);
        check (h2 < h3 - 60.0f, buf);
    }

    {   // different ceilings: even harmonics appear
        ShearEngine e;
        e.prepare (kFs, 512);
        auto p = neutral();
        p.posCeilDb = -9.0f; p.negCeilDb = -3.0f; p.driveDb = 12.0f;

        const auto db = spectrumDb (run (e, p, sine (f0, 1.0, n)).l);
        const float h1 = peakNear (db, f0), h2 = peakNear (db, 2 * f0);
        char buf[200];
        std::snprintf (buf, sizeof buf, "asymmetric ceilings: 2nd harmonic is %.1f dB below the fundamental", h1 - h2);
        check (h1 - h2 < 30.0f, buf);
    }

    {   // skew alone creates even harmonics, and the DC filter removes the DC it causes
        ShearEngine e;
        e.prepare (kFs, 512);
        auto p = neutral();
        p.posCeilDb = p.negCeilDb = -6.0f; p.driveDb = 6.0f; p.skew = 60.0f;

        p.dcFilter = false;
        const auto raw = run (e, p, sine (f0, 0.8, n));
        double dcRaw = 0; for (size_t i = 24000; i < n; ++i) dcRaw += raw.l[i]; dcRaw /= (double) (n - 24000);

        ShearEngine e2;
        e2.prepare (kFs, 512);
        p.dcFilter = true;
        const auto filt = run (e2, p, sine (f0, 0.8, n));
        double dcFilt = 0; for (size_t i = 24000; i < n; ++i) dcFilt += filt.l[i]; dcFilt /= (double) (n - 24000);

        const auto db = spectrumDb (filt.l);
        const float h1 = peakNear (db, f0), h2 = peakNear (db, 2 * f0);

        char buf[200];
        std::snprintf (buf, sizeof buf, "skew 60%%: 2nd harmonic %.1f dB below fundamental", h1 - h2);
        check (h1 - h2 < 35.0f, buf);
        std::snprintf (buf, sizeof buf, "DC filter: average level %.4f without, %.5f with", dcRaw, dcFilt);
        check (std::abs (dcFilt) < std::abs (dcRaw) * 0.1 && std::abs (dcRaw) > 0.01, buf);
    }
}

void testPassband()
{
    std::printf ("\nPassband (clipper out of the way, so only the oversampling filters act)\n");

    for (bool linear : { true, false })
    {
        for (int os : { 0, 1, 3 })
        {
            char buf[240];
            int len = std::snprintf (buf, sizeof buf, "%s %2dx: ", linear ? "linear phase" : "low latency ", 1 << (os + 1));
            bool ok = true;

            for (double hz : { 100.0, 1000.0, 10000.0, 16000.0 })
            {
                ShearEngine e;
                e.prepare (kFs, 512);
                auto p = neutral();
                p.osIndex = os; p.linearPhase = linear;
                const auto out = run (e, p, sine (hz, 0.5, 24000));
                const float gain = 20.0f * std::log10 (rms (out.l, 12000) / (0.5f / std::sqrt (2.0f)));
                len += std::snprintf (buf + len, sizeof buf - (size_t) len, "%.0f Hz %+.2f dB  ", hz, gain);
                if (hz <= 10000.0 && std::abs (gain) > 0.3f) ok = false;
            }

            check (ok, buf);
        }
    }
}

void testAliasing()
{
    std::printf ("\nAliasing\n");

    const double f0 = 2356.0 * kFs / 16384.0;   // about 6.9 kHz
    float aliasDb[4] = {};

    for (int os = 0; os < 4; ++os)
    {
        ShearEngine e;
        e.prepare (kFs, 512);
        auto p = neutral();
        p.posCeilDb = p.negCeilDb = -6.0f; p.driveDb = 18.0f; p.osIndex = os;

        const auto db = spectrumDb (run (e, p, sine (f0, 0.9, 48000)).l);

        // energy outside the real harmonics (1, 2, 3 x f0 are below Nyquist) is aliasing
        double alias = 0.0;
        for (int b = 20; b < (int) db.size(); ++b)
        {
            bool harmonic = false;
            for (int h = 1; h <= 3; ++h)
                if (std::abs (b - binFor (h * f0)) <= 5) harmonic = true;
            if (! harmonic) alias += std::pow (10.0, db[(size_t) b] / 10.0);
        }
        aliasDb[os] = (float) (10.0 * std::log10 (alias + 1.0e-20));
    }

    char buf[200];
    std::snprintf (buf, sizeof buf, "alias energy: 2x %.1f dB, 4x %.1f dB, 8x %.1f dB, 16x %.1f dB",
                   aliasDb[0], aliasDb[1], aliasDb[2], aliasDb[3]);
    check (aliasDb[1] < aliasDb[0] - 3.0f && aliasDb[3] < aliasDb[0] - 12.0f, buf);
}

void testDelta()
{
    std::printf ("\nDelta listen\n");

    auto p = neutral();
    p.posCeilDb = -6.0f; p.negCeilDb = -3.0f; p.driveDb = 0.0f; p.skew = 0.0f;
    const auto in = noise (0.4, 20000);

    ShearEngine a, b, c;
    a.prepare (kFs, 512); b.prepare (kFs, 512); c.prepare (kFs, 512);

    p.delta = false;
    const auto wet = run (a, p, in);
    p.delta = true;
    const auto del = run (b, p, in);

    p.delta = false; p.mix = 0.0f;
    const auto dry = run (c, p, in);

    float worst = 0.0f;
    for (size_t i = 2000; i < in.l.size(); ++i)
        worst = std::max (worst, std::abs (wet.l[i] + del.l[i] - dry.l[i]));

    char buf[200];
    std::snprintf (buf, sizeof buf, "clipped signal + delta signal = input (worst error %.2e)", worst);
    check (worst < 1.0e-4f, buf);
}

void testAutoGain()
{
    std::printf ("\nAuto gain\n");

    ShearEngine e;
    e.prepare (kFs, 512);
    auto p = neutral();
    p.posCeilDb = -9.0f; p.negCeilDb = -6.0f; p.driveDb = 12.0f; p.autoGain = true;

    const auto in = noise (0.1, 48000 * 6);
    const auto out = run (e, p, in);

    const float rin = rms (in.l, 48000 * 4), rout = rms (out.l, 48000 * 4);
    char buf[200];
    std::snprintf (buf, sizeof buf, "output loudness matches input within %.2f dB", 20.0f * std::log10 (rout / rin));
    check (std::abs (20.0f * std::log10 (rout / rin)) < 0.7f, buf);
}

void testLoudnessTarget()
{
    std::printf ("\nLoudness target\n");

    ShearEngine e;
    e.prepare (kFs, 512);
    auto p = neutral();
    p.posCeilDb = -4.7f; p.negCeilDb = -1.9f; p.posHard = 82.0f; p.negHard = 34.0f;
    p.loudnessTarget = true; p.targetLufs = -16.0f; p.driveDb = 0.0f;

    const auto in = noise (0.07, 48000 * 30);
    run (e, p, in);

    const float lufs = e.getAnalysis().lufs.load();
    const float drive = e.getAnalysis().autoDriveDb.load();
    char buf[200];
    std::snprintf (buf, sizeof buf, "measured %.2f LUFS for a -16.0 target, automatic drive %.1f dB", lufs, drive);
    check (std::abs (lufs + 16.0f) < 1.0f && drive > 0.5f && drive < 24.0f, buf);
}

void testBypass()
{
    std::printf ("\nBypass\n");

    ShearEngine e;
    e.prepare (kFs, 512);
    auto p = neutral();
    p.posCeilDb = -12.0f; p.driveDb = 12.0f;

    const auto in = noise (0.3, 20000);
    p.bypass = true;
    const auto out = run (e, p, in);
    const int lat = e.getLatencySamples();

    float worst = 0.0f;
    for (size_t i = 8000; i < in.l.size(); ++i)
        worst = std::max (worst, std::abs (out.l[i] - in.l[i - (size_t) lat]));

    char buf[200];
    std::snprintf (buf, sizeof buf, "bypassed output is the input delayed by %d samples (worst error %.1e)", lat, worst);
    check (worst < 1.0e-7f, buf);
}

void testExtremesAndSwitching()
{
    std::printf ("\nStability\n");

    {
        ShearEngine e;
        e.prepare (kFs, 512);
        EngineParams p;
        p.posCeilDb = -24.0f; p.negCeilDb = -24.0f; p.posHard = 0.0f; p.negHard = 0.0f;
        p.posShape = 100.0f; p.negShape = 0.0f; p.skew = 100.0f; p.driveDb = 24.0f; p.outputDb = 0.0f;
        p.osIndex = 3; p.linearPhase = false; p.autoGain = true;
        const auto out = run (e, p, noise (1.0, 48000));
        check (allFinite (out, 8.0f), "extreme settings at 16x low-latency: output stays finite and bounded");
    }

    {
        ShearEngine e;
        e.prepare (kFs, 512);
        EngineParams p;
        bool ok = true;
        const auto in = noise (0.3, 4000);

        for (int i = 0; i < 40 && ok; ++i)
        {
            p.osIndex = i % 4;
            p.linearPhase = (i / 4) % 2 == 0;
            p.bypass = (i % 7) == 3;
            p.delta = (i % 5) == 2;
            ok = allFinite (run (e, p, in), 8.0f);
        }

        check (ok, "switching oversampling, filter type, bypass and delta on the fly stays finite");
    }

    {
        ShearEngine e;
        e.prepare (96000.0, 512);
        EngineParams p;
        Signal s = noise (0.3, 20000);
        check (allFinite (run (e, p, s), 8.0f), "runs at 96 kHz");
    }

    {
        ShearEngine e;
        e.prepare (kFs, 512);
        EngineParams p;
        juce::AudioBuffer<float> mono (1, 777);
        for (int i = 0; i < 777; ++i) mono.setSample (0, i, 0.5f * std::sin (0.05f * (float) i));
        e.process (mono, p);
        bool finite = true;
        for (int i = 0; i < 777; ++i) finite = finite && std::isfinite (mono.getSample (0, i));
        check (finite, "mono buffers work");
    }
}

} // namespace

int main()
{
    // print everything straight away, so if something crashes we can see how far the run got
    std::setvbuf (stdout, nullptr, _IONBF, 0);

   #ifdef _WIN32
    SetUnhandledExceptionFilter ([] (EXCEPTION_POINTERS* e) -> LONG
    {
        std::printf ("\nCRASH: exception code 0x%08lX at address %p\n",
                     (unsigned long) e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress);
        if (e->ExceptionRecord->ExceptionCode == 0xC0000005 && e->ExceptionRecord->NumberParameters >= 2)
            std::printf ("  access violation: %s address %p\n",
                         e->ExceptionRecord->ExceptionInformation[0] ? "writing" : "reading",
                         (void*) e->ExceptionRecord->ExceptionInformation[1]);
        return EXCEPTION_EXECUTE_HANDLER;
    });
   #endif

    std::printf ("Shear engine tests\n");

    testShaperMath();
    testLatencyAndAlignment();
    testCeilingsAndAsymmetry();
    testPassband();
    testAliasing();
    testDelta();
    testAutoGain();
    testLoudnessTarget();
    testBypass();
    testExtremesAndSwitching();

    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
