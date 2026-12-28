#pragma once

#include <cmath>

// ITU-R BS.1770 "K" weighting (high shelf + high pass), for estimating loudness in LUFS.
// Coefficients are derived for any sample rate from the standard's analogue prototype.

namespace shear
{
class KWeighting
{
public:
    void prepare (double fs) noexcept
    {
        const double pi = 3.14159265358979323846;

        {   // stage 1: high shelf, +4 dB around 1.7 kHz
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (pi * f0 / fs);
            const double Vh = std::pow (10.0, G / 20.0);
            const double Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            b0 = (Vh + Vb * K / Q + K * K) / a0;
            b1 = 2.0 * (K * K - Vh) / a0;
            b2 = (Vh - Vb * K / Q + K * K) / a0;
            a1 = 2.0 * (K * K - 1.0) / a0;
            a2 = (1.0 - K / Q + K * K) / a0;
        }

        {   // stage 2: high pass around 38 Hz
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (pi * f0 / fs);
            const double a0 = 1.0 + K / Q + K * K;
            c1 = 2.0 * (K * K - 1.0) / a0;
            c2 = (1.0 - K / Q + K * K) / a0;
        }

        reset();
    }

    void reset() noexcept { s1a = s1b = s2a = s2b = 0.0; }

    float process (float x) noexcept
    {
        const double in = (double) x;

        const double y = b0 * in + s1a;
        s1a = b1 * in - a1 * y + s1b;
        s1b = b2 * in - a2 * y;

        const double z = y + s2a;            // numerator is [1, -2, 1]
        s2a = -2.0 * y - c1 * z + s2b;
        s2b = y - c2 * z;

        return (float) z;
    }

private:
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double c1 = 0, c2 = 0;
    double s1a = 0, s1b = 0, s2a = 0, s2b = 0;
};

} // namespace shear
