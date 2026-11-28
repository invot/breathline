#pragma once

#include <algorithm>
#include <cmath>

namespace bl
{
/** Stereo-linked dynamic high shelf. No buffering or allocation on the audio thread. */
class DeEsser
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        frequency = std::min (4500.0, sr * 0.2);
        const double w = 2.0 * pi * frequency / sr;
        const double c = std::cos (w), alpha = std::sin (w) / std::sqrt (2.0);
        for (auto& f : detector)
            f.set ((1.0 + c) * 0.5, -(1.0 + c), (1.0 + c) * 0.5,
                   1.0 + alpha, -2.0 * c, 1.0 - alpha);
        energyCoef = 1.0 - std::exp (-1.0 / (0.002 * sr));
        attackCoef = 1.0 - std::exp (-1.0 / (0.001 * sr));
        releaseCoef = 1.0 - std::exp (-1.0 / (0.060 * sr));
        reset();
    }

    void reset()
    {
        for (auto& f : detector) f.reset();
        for (auto& f : shelf) { f.reset(); f.set (1, 0, 0, 1, 0, 0); }
        highEnergy = fullEnergy = reductionDb = 0.0;
        update = 0;
    }

    void process (float& left, float& right, bool enabled, float depthDb)
    {
        const double highL = detector[0].process (left);
        const double highR = detector[1].process (right);
        highEnergy += energyCoef * (std::max (highL * highL, highR * highR) - highEnergy);
        fullEnergy += energyCoef * (std::max ((double) left * left, (double) right * right) - fullEnergy);
        // Both relative HF dominance and absolute level must indicate a sibilant.
        const double dominance = std::clamp ((highEnergy / (fullEnergy + 1.0e-15) - 0.35) / 0.40, 0.0, 1.0);
        const double level = std::clamp ((std::sqrt (highEnergy) - 0.008) / 0.024, 0.0, 1.0);
        const double target = enabled ? std::clamp ((double) depthDb, -18.0, 0.0) * dominance * level : 0.0;
        reductionDb += (target < reductionDb ? attackCoef : releaseCoef) * (target - reductionDb);
        if (++update >= 16)
        {
            update = 0;
            setShelf (reductionDb < -0.0001 ? reductionDb : 0.0);
        }
        const float filteredL = (float) shelf[0].process (left);
        const float filteredR = (float) shelf[1].process (right);
        if (reductionDb < -0.0001)
        {
            left = filteredL;
            right = filteredR;
        }
    }

    float gain() const { return (float) std::pow (10.0, reductionDb / 20.0); }

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void set (double n0, double n1, double n2, double d0, double d1, double d2)
        { b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0; }
        double process (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void reset() { z1 = z2 = 0; }
    };

    void setShelf (double db)
    {
        const double a = std::pow (10.0, db / 40.0);
        const double w = 2.0 * pi * frequency / sr;
        const double c = std::cos (w), beta = std::sin (w) * std::sqrt (2.0 * a);
        for (auto& f : shelf)
            f.set (a * ((a + 1) + (a - 1) * c + beta),
                   -2 * a * ((a - 1) + (a + 1) * c),
                   a * ((a + 1) + (a - 1) * c - beta),
                   (a + 1) - (a - 1) * c + beta,
                   2 * ((a - 1) - (a + 1) * c),
                   (a + 1) - (a - 1) * c - beta);
    }

    static constexpr double pi = 3.14159265358979323846;
    Biquad detector[2], shelf[2];
    double sr = 48000, frequency = 4500;
    double energyCoef = 0, attackCoef = 0, releaseCoef = 0;
    double highEnergy = 0, fullEnergy = 0, reductionDb = 0;
    int update = 0;
};
} // namespace bl
