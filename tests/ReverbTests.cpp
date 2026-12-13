#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "ocean/dsp/reverb/FdnReverb.h"
#include "ocean/dsp/core/Utilities.h"

#include <cmath>
#include <vector>

using namespace ocean::dsp;
using namespace ocean::dsp::reverb;

namespace
{
    /** Impulse response energy (L+R) of the reverb. */
    std::vector<double> impulseEnergy (FdnReverb& r, double sr, double seconds)
    {
        std::vector<double> e (static_cast<size_t> (seconds * sr));
        for (size_t n = 0; n < e.size(); ++n)
        {
            float l, rr;
            r.process (n == 0 ? 1.0f : 0.0f, n == 0 ? 1.0f : 0.0f, l, rr);
            e[n] = static_cast<double> (l) * l + static_cast<double> (rr) * rr;
        }
        return e;
    }

    /** RT60 from the Schroeder energy decay curve, fitted between -5 and -35 dB. */
    double measureRt60 (const std::vector<double>& e, double sr)
    {
        std::vector<double> edc (e.size());
        double acc = 0.0;
        for (size_t i = e.size(); i-- > 0;) { acc += e[i]; edc[i] = acc; }
        const double total = edc[0];
        double t5 = -1, t35 = -1;
        for (size_t i = 0; i < edc.size(); ++i)
        {
            const double db = 10.0 * std::log10 (edc[i] / total + 1e-300);
            if (t5 < 0 && db <= -5.0)  t5 = static_cast<double> (i) / sr;
            if (t35 < 0 && db <= -35.0) { t35 = static_cast<double> (i) / sr; break; }
        }
        return 2.0 * (t35 - t5);
    }
}

TEST_CASE ("FDN reverb: measured RT60 matches the decay setting")
{
    const double sr = 48000.0;
    for (float decay : { 1.0f, 2.5f, 5.0f })
        for (float size : { 0.2f, 0.8f })
        {
            FdnReverb r;
            FdnReverb::Settings s;
            s.size = size; s.decaySec = decay; s.dampHz = 20000.0f; s.modDepth = 0.0f;
            r.set (s);
            r.prepare (sr);
            const auto e = impulseEnergy (r, sr, decay * 1.6);
            const double rt = measureRt60 (e, sr);
            INFO ("decay " << decay << " size " << size << " measured " << rt);
            REQUIRE (rt > decay * 0.8);
            REQUIRE (rt < decay * 1.2);
        }
}

TEST_CASE ("FDN reverb: silence in gives silence out, and output is dense and stereo")
{
    const double sr = 48000.0;
    FdnReverb r;
    r.prepare (sr);
    for (int n = 0; n < 48000; ++n)
    {
        float l, rr;
        r.process (0.0f, 0.0f, l, rr);
        REQUIRE (l == 0.0f);
        REQUIRE (rr == 0.0f);
    }

    // Impulse: L and R should be decorrelated (stereo) but carry similar energy
    double eL = 0, eR = 0, cross = 0;
    for (int n = 0; n < 96000; ++n)
    {
        float l, rr;
        r.process (n == 0 ? 1.0f : 0.0f, n == 0 ? 1.0f : 0.0f, l, rr);
        eL += l * l; eR += rr * rr; cross += l * rr;
    }
    const double corr = cross / std::sqrt (eL * eR);
    INFO ("L/R correlation " << corr << " energy L " << eL << " R " << eR);
    REQUIRE (std::abs (corr) < 0.5);
    REQUIRE (eL / eR > 0.5);
    REQUIRE (eL / eR < 2.0);
}

TEST_CASE ("FDN reverb: stable with the longest decay, loud noise and fast setting changes")
{
    const double sr = 44100.0;
    FdnReverb r;
    r.prepare (sr);
    uint64_t seed = 9;
    float peak = 0.0f;
    for (int n = 0; n < 44100 * 20; ++n)
    {
        if (n % 4410 == 0)
        {
            FdnReverb::Settings s;
            s.size = static_cast<float> (hashToUnit (seed, static_cast<uint64_t> (n)));
            s.decaySec = n < 44100 * 10 ? 30.0f : 0.2f;
            s.dampHz = 500.0f + 19000.0f * static_cast<float> (hashToUnit (seed + 1, static_cast<uint64_t> (n)));
            s.preDelayMs = 250.0f * static_cast<float> (hashToUnit (seed + 2, static_cast<uint64_t> (n)));
            r.set (s);
        }
        seed = splitmix64 (seed);
        const float in = n < 44100 * 5 ? static_cast<float> ((seed >> 11) * (2.0 / 9007199254740992.0) - 1.0) : 0.0f;
        float l, rr;
        r.process (in, in, l, rr);
        REQUIRE (std::isfinite (l));
        peak = std::max (peak, std::abs (l));
    }
    INFO ("peak " << peak);
    REQUIRE (peak < 20.0f);
}

TEST_CASE ("FDN reverb: pre-delay shifts the onset of the tail")
{
    const double sr = 48000.0;
    FdnReverb r;
    FdnReverb::Settings s;
    s.preDelayMs = 100.0f;
    r.set (s);
    r.prepare (sr);
    int first = -1;
    for (int n = 0; n < 48000 && first < 0; ++n)
    {
        float l, rr;
        r.process (n == 0 ? 1.0f : 0.0f, n == 0 ? 1.0f : 0.0f, l, rr);
        if (std::abs (l) + std::abs (rr) > 1e-6f) first = n;
    }
    INFO ("first output at " << first);
    REQUIRE (first >= 4800);
    REQUIRE (first < 4800 + 3000);
}
