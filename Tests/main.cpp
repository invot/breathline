// Headless checks for the breath engine. The signals are synthesised: phrases
// with a real harmonic series and vibrato, inhales shaped like the real thing
// (broadband noise with body, rising then falling), and the confusable cases --
// an attached "s", a word-initial "s" after a gap, and steady room hiss.

#include "core/BreathEngine.h"
#include "DeEsserChecks.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

namespace
{
    int failures = 0;

    void check (bool ok, const char* what)
    {
        std::fprintf (stderr, "%s  %s\n", ok ? "[ok]  " : "[FAIL]", what);

        if (! ok)
            ++failures;
    }

    constexpr double kSr = 48000.0;

    struct Rng
    {
        std::uint32_t s = 0x9e3779b9u;

        float next()
        {
            s = s * 1664525u + 1013904223u;
            return (float) ((s >> 8) & 0xffffff) / 8388608.0f - 1.0f;
        }

        float uniform() { return 0.5f * (next() + 1.0f); }
    };

    struct OnePole
    {
        float z = 0.0f, a = 0.2f;
        float lp (float x) { z += a * (x - z); return z; }
    };

    struct Signal
    {
        std::vector<float> l, r;

        explicit Signal (double seconds)
            : l ((size_t) (seconds * kSr), 0.0f),
              r ((size_t) (seconds * kSr), 0.0f) {}

        int index (double seconds) const { return (int) std::lround (seconds * kSr); }
    };

    /** Shaped noise: high-passed to drop rumble, low-passed to the given top.
        This is what breath sounds like in a close mic. */
    void addNoise (Signal& sig, double t0, double dur, float levelDb,
                   float hpHz, float lpHz, float attack, float release)
    {
        const int start = sig.index (t0);
        const int length = sig.index (dur);
        const int fadeIn = std::max (1, sig.index (attack));
        const int fadeOut = std::max (1, sig.index (release));

        std::vector<float> raw ((size_t) length, 0.0f);
        Rng rng;
        OnePole hp, lp1, lp2;

        hp.a = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * hpHz / kSr));
        lp1.a = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * lpHz / kSr));
        lp2.a = lp1.a;

        double energy = 0.0;

        for (int i = 0; i < length; ++i)
        {
            const float n = rng.next();
            const float high = n - hp.lp (n);
            const float shaped = lp2.lp (lp1.lp (high));

            float env = 1.0f;

            if (i < fadeIn)
                env = 0.5f - 0.5f * std::cos (3.14159265358979f * (float) i / (float) fadeIn);
            else if (i > length - fadeOut)
                env = 0.5f - 0.5f * std::cos (3.14159265358979f * (float) (length - i) / (float) fadeOut);

            const float v = shaped * env;
            raw[(size_t) i] = v;
            energy += (double) v * v;
        }

        const double rms = std::sqrt (energy / (double) std::max (1, length));
        const float gain = rms > 1.0e-9 ? (float) (std::pow (10.0, levelDb / 20.0) / rms) : 0.0f;

        for (int i = 0; i < length && start + i < (int) sig.l.size(); ++i)
        {
            const float v = raw[(size_t) i] * gain;
            sig.l[(size_t) (start + i)] += v;
            sig.r[(size_t) (start + i)] += v * 0.98f;
        }
    }

    /** A sung phrase: harmonic series, gentle vibrato, soft edges. */
    void addPhrase (Signal& sig, double t0, double dur, double f0, float levelDb)
    {
        const int start = sig.index (t0);
        const int length = sig.index (dur);

        std::vector<float> raw ((size_t) length, 0.0f);
        Rng rng;
        double phase = 0.0;
        double energy = 0.0;

        for (int i = 0; i < length; ++i)
        {
            const double t = (double) i / kSr;
            const double vibrato = 0.18 * std::sin (2.0 * 3.14159265358979 * 5.2 * t);
            const double freq = f0 * std::pow (2.0, vibrato / 12.0);

            phase += 2.0 * 3.14159265358979 * freq / kSr;

            double s = 0.0;

            for (int h = 1; h <= 8; ++h)
                s += std::sin (phase * h) / (double) h;

            s += 0.015 * (double) rng.next();

            const double fade = 0.03;
            double env = 1.0;

            if (t < fade)
                env = 0.5 - 0.5 * std::cos (3.14159265358979 * t / fade);
            else if (t > dur - 0.06)
                env = 0.5 - 0.5 * std::cos (3.14159265358979 * (dur - t) / 0.06);

            const float v = (float) (s * env);
            raw[(size_t) i] = v;
            energy += (double) v * v;
        }

        const double rms = std::sqrt (energy / (double) std::max (1, length));
        const float gain = rms > 1.0e-9 ? (float) (std::pow (10.0, levelDb / 20.0) / rms) : 0.0f;

        for (int i = 0; i < length && start + i < (int) sig.l.size(); ++i)
        {
            const float v = raw[(size_t) i] * gain;
            sig.l[(size_t) (start + i)] += v;
            sig.r[(size_t) (start + i)] += v;
        }
    }

    struct Result
    {
        std::vector<float> out;
        std::vector<bl::DisplayPoint> display;
        int breaths = 0;
        float removedSeconds = 0.0f;
        int latency = 0;
    };

    Result run (const Signal& sig, float tolerance, bool gapsOnly = true,
                bl::MonitorMode monitor = bl::MonitorMode::result, bool bypass = false, bool inhale = true, bool exhale = false)
    {
        bl::BreathEngine engine;
        engine.prepare (kSr, 512);

        Result result;
        result.out.assign (sig.l.size(), 0.0f);
        result.latency = engine.latencySamples();

        std::vector<float> l (sig.l), r (sig.r);

        bl::BreathSettings settings;
        settings.inhaleEnabled = inhale;
        settings.exhaleEnabled = exhale;
        settings.reductionDb = -15.0f;
        settings.tolerance = tolerance;
        settings.smoothMs = 30.0f;
        settings.gapsOnly = gapsOnly;

        for (size_t pos = 0; pos < l.size(); )
        {
            const int n = (int) std::min<size_t> (512, l.size() - pos);

            // A fresh block each time, like a host with a silence-clamped tail.
            engine.process (l.data() + pos, r.data() + pos, n, settings, monitor, bypass);
            std::copy (l.begin() + (long) pos, l.begin() + (long) pos + n, result.out.begin() + (long) pos);

            pos += (size_t) n;
        }

        while (true)
        {
            bl::DisplayPoint p;

            if (! engine.popDisplay (p))
                break;

            result.display.push_back (p);
        }

        result.breaths = engine.breathCount();
        result.removedSeconds = engine.removedSeconds();
        return result;
    }

    /** Gain per sample, recovered by dividing the output by the delayed input. */
    std::vector<float> effectiveGain (const Signal& sig, const Result& res, float silenceFloor = 0.02f)
    {
        std::vector<float> g (sig.l.size(), 1.0f);

        for (size_t i = (size_t) res.latency; i < sig.l.size(); ++i)
        {
            const float dry = sig.l[i - (size_t) res.latency];

            if (std::abs (dry) > silenceFloor)
                g[i] = res.out[i] / dry;
        }

        return g;
    }

    struct Segment { double start, end; float minGain; };

    /** Reduced runs in input time, merged across the silent samples inside a
        breath and filtered of the one-sample flickers at zero crossings. */
    std::vector<Segment> reducedSegments (const std::vector<float>& g, int latency)
    {
        std::vector<Segment> out;
        int start = -1, lastReduced = -1;
        const int mergeGap = (int) (0.05 * kSr);

        for (size_t i = 0; i < g.size(); ++i)
        {
            const bool on = g[i] < 0.95f;

            if (on)
            {
                if (start < 0)
                    start = (int) i;

                lastReduced = (int) i;
            }
            else if (start >= 0 && (int) i - lastReduced > mergeGap)
            {
                if (lastReduced - start > (int) (0.015 * kSr))
                {
                    float lowest = 1.0f;

                    for (int j = start; j <= lastReduced; ++j)
                        lowest = std::min (lowest, g[(size_t) j]);

                    out.push_back ({ (double) (start - latency) / kSr,
                                     (double) (lastReduced - latency) / kSr, lowest });
                }

                start = -1;
            }
        }

        return out;
    }

    float minGainIn (const std::vector<float>& g, double t0, double t1)
    {
        float lowest = 1.0f;

        for (int i = (int) (t0 * kSr); i < (int) (t1 * kSr) && i < (int) g.size(); ++i)
            if (i >= 0)
                lowest = std::min (lowest, g[(size_t) i]);

        return lowest;
    }

    float maxDifference (const std::vector<float>& a, const std::vector<float>& b,
                         double t0, double t1, int latency)
    {
        float worst = 0.0f;

        for (int i = (int) (t0 * kSr) + latency; i < (int) (t1 * kSr) + latency && i < (int) a.size(); ++i)
            if (i - latency >= 0)
                worst = std::max (worst, std::abs (a[(size_t) i] - b[(size_t) (i - latency)]));

        return worst;
    }

    Signal buildTake()
    {
        Signal sig (12.0);

        addNoise (sig, 0.70, 0.40, -26.0f, 350.0f, 4200.0f, 0.055f, 0.09f);    // A
        addPhrase (sig, 1.20, 1.80, 196.0, -20.0f);

        addNoise (sig, 3.15, 0.45, -23.0f, 320.0f, 4800.0f, 0.07f, 0.10f);     // B
        addPhrase (sig, 3.70, 1.70, 220.0, -20.0f);

        // An "s" glued to the end of the phrase: no gap, so no region may start.
        addNoise (sig, 5.36, 0.10, -21.0f, 4300.0f, 12000.0f, 0.008f, 0.02f);

        addNoise (sig, 5.65, 0.35, -32.0f, 380.0f, 4600.0f, 0.06f, 0.08f);     // C, quiet

        addPhrase (sig, 6.10, 1.90, 174.0, -20.0f);

        // A word-initial "s" after a proper gap: the hardest false positive.
        addNoise (sig, 8.10, 0.10, -20.0f, 4300.0f, 12000.0f, 0.006f, 0.02f);
        addPhrase (sig, 8.21, 1.79, 174.0, -20.0f);

        // A constant room/interface bed under the whole take: present before
        // and after every phrase, so it is the floor, not an inhale.
        addNoise (sig, 0.0, 12.0, -52.0f, 500.0f, 9000.0f, 0.002f, 0.002f);

        return sig;
    }
}

int main()
{
    failures += runDeEsserChecks();
    const auto take = buildTake();
    {
        const auto off = run (take, 0.58f, true, bl::MonitorMode::result, false, false, false);
        check (maxDifference (off.out, take.l, 0.5, 11.0, off.latency) < 1.0e-6f,
               "both stages disabled preserve the delayed input");
        check (off.breaths == 0 && off.removedSeconds == 0, "disabled Inhale does not accumulate removal statistics");
        const auto exhale = run (take, 0.58f, true, bl::MonitorMode::result, false, false, true);
        double inhaleDry = 0, inhaleWet = 0;
        for (int i = take.index (0.8); i < take.index (1.0); ++i)
        {
            inhaleDry += (double) take.l[(size_t) i] * take.l[(size_t) i];
            const float wet = exhale.out[(size_t) (i + exhale.latency)];
            inhaleWet += (double) wet * wet;
        }
        check (inhaleWet > 0.90 * inhaleDry,
               "Exhale alone preserves inhale energy instead of applying the Inhale volume ride");
        check (maxDifference (exhale.out, take.l, 5.36, 5.45, exhale.latency) > 0.001f,
               "Exhale alone attenuates an attached sibilant");
        const auto both = run (take, 0.58f, true, bl::MonitorMode::result, false, true, true);
        const auto gain = effectiveGain (take, both);
        check (minGainIn (gain, 0.80, 1.05) < 0.35f,
               "both enabled still reduce inhales");
        const auto removed = run (take, 0.58f, true, bl::MonitorMode::removed, false, true, true);
        const auto original = run (take, 0.58f, true, bl::MonitorMode::original, false, true, true);
        const auto bypass = run (take, 0.58f, true, bl::MonitorMode::removed, true, true, true);
        float error = 0.0f;
        for (size_t i = (size_t) both.latency + 24000; i < both.out.size(); ++i)
        {
            const float dry = take.l[i - (size_t) both.latency];
            error = std::max (error, std::abs (both.out[i] + removed.out[i] - dry));
        }
        check (error < 1.0e-6f, "combined Result plus Removed reconstruct the dry signal");
        check (maxDifference (original.out, take.l, 0.5, 11.0, original.latency) < 1.0e-6f
            && maxDifference (bypass.out, take.l, 0.5, 11.0, bypass.latency) < 1.0e-6f,
               "Original and Bypass remain dry with both stages enabled");
    }

    // ---- the default setting -------------------------------------------------
    {
        const auto result = run (take, 0.58f);
        const auto gain = effectiveGain (take, result);

        std::fprintf (stderr, "        latency %d samples, %d breaths, %.2f s removed\n",
                      result.latency, result.breaths, result.removedSeconds);

        for (const auto& seg : reducedSegments (gain, result.latency))
            std::fprintf (stderr, "        reduced %.3f - %.3f s, min gain %.3f\n",
                          seg.start, seg.end, seg.minGain);

        // What the detector itself reported, at hop resolution.
        {
            const double rate = 375.0;
            int runStart = -1;

            for (size_t i = 0; i <= result.display.size(); ++i)
            {
                const bool on = i < result.display.size() && result.display[i].breath;

                if (on && runStart < 0)
                    runStart = (int) i;
                else if (! on && runStart >= 0)
                {
                    std::fprintf (stderr, "        detected %.3f - %.3f s\n",
                                  (double) runStart / rate, (double) i / rate);
                    runStart = -1;
                }
            }
        }

        check (result.breaths == 3, "finds the three inhales and nothing else");

        check (minGainIn (gain, 0.80, 1.05) < 0.35f, "inhale A is reduced");
        check (minGainIn (gain, 3.30, 3.55) < 0.35f, "inhale B is reduced");
        check (minGainIn (gain, 5.72, 5.95) < 0.55f, "the quiet inhale C is reduced");

        // The phrases are untouched: output equals the delayed input exactly.
        bool untouched = true;

        for (const auto& window : { std::pair<double, double> { 1.30, 2.85 },
                                    { 3.80, 5.30 },
                                    { 6.20, 7.90 },
                                    { 8.30, 9.95 } })
        {
            if (maxDifference (result.out, take.l, window.first, window.second, result.latency) > 1.0e-6f)
                untouched = false;
        }

        check (untouched, "every sung phrase comes out bit-identical");

        const auto sAttached = maxDifference (result.out, take.l, 5.36, 5.45, result.latency);
        check (sAttached < 1.0e-6f, "an attached \"s\" is left alone");

        const auto sInitial = maxDifference (result.out, take.l, 8.10, 8.20, result.latency);
        check (sInitial < 1.0e-6f, "a word-initial \"s\" after a gap is left alone");

        const auto hiss = maxDifference (result.out, take.l, 10.30, 11.90, result.latency);
        check (hiss < 1.0e-6f, "steady hiss is left alone");

        const auto regions = reducedSegments (gain, result.latency);

        check (regions.size() == 3, "the output is reduced in exactly three places");

        if (regions.size() == 3)
        {
            check (std::abs (regions[0].start - 0.70) < 0.06
                       && std::abs (regions[0].end - 1.10) < 0.10,
                   "the first region lands on the first inhale");
            check (std::abs (regions[1].start - 3.15) < 0.06
                       && std::abs (regions[1].end - 3.60) < 0.10,
                   "the second region lands on the second inhale");
            check (std::abs (regions[2].start - 5.65) < 0.06
                       && std::abs (regions[2].end - 6.00) < 0.10,
                   "the third region lands on the quiet inhale");
        }

        // Fades must be ramps, not steps.
        float biggestStep = 0.0f;
        const size_t from = (size_t) result.latency + 1;

        for (size_t i = from; i < gain.size(); ++i)
            if (std::abs (take.l[i - (size_t) result.latency]) > 0.02f
                && std::abs (take.l[i - 1 - (size_t) result.latency]) > 0.02f)
                biggestStep = std::max (biggestStep, std::abs (gain[i] - gain[i - 1]));

        std::fprintf (stderr, "        largest gain step between samples: %.4f\n", biggestStep);

        if (biggestStep > 0.02f)
        {
            for (size_t i = from; i < gain.size(); ++i)
            {
                if (std::abs (take.l[i - (size_t) result.latency]) > 0.02f
                    && std::abs (take.l[i - 1 - (size_t) result.latency]) > 0.02f
                    && std::abs (gain[i] - gain[i - 1]) > 0.02f)
                {
                    std::fprintf (stderr, "        step at %.4f s: %.3f -> %.3f\n",
                                  (double) i / kSr, gain[i - 1], gain[i]);
                    break;
                }
            }
        }
        check (biggestStep < 0.02f, "gain only ever ramps, never steps");
    }

    // ---- tightened: fewer, only the obvious ---------------------------------
    {
        const auto result = run (take, 0.10f);

        std::fprintf (stderr, "        tolerance 10%%: %d breaths\n", result.breaths);
        check (result.breaths <= 3, "a tight tolerance never finds more than the default");
    }

    // ---- opened up: still nothing in the phrases ----------------------------
    {
        const auto result = run (take, 1.0f);

        std::fprintf (stderr, "        tolerance 100%%: %d breaths\n", result.breaths);

        bool phrasesSafe = true;

        for (const auto& window : { std::pair<double, double> { 1.30, 2.85 },
                                    { 3.80, 5.30 },
                                    { 6.20, 7.90 },
                                    { 8.30, 9.95 } })
        {
            if (maxDifference (result.out, take.l, window.first, window.second, result.latency) > 1.0e-6f)
                phrasesSafe = false;
        }

        check (phrasesSafe, "even at the loosest tolerance the phrases are untouched");
    }

    // ---- between phrases off: mid-phrase breaths are allowed ---------------
    {
        Signal midPhrase (5.0);
        addPhrase (midPhrase, 0.2, 1.2, 200.0, -20.0f);
        addNoise (midPhrase, 1.42, 0.35, -28.0f, 350.0f, 4500.0f, 0.05f, 0.08f);  // right after the note
        addPhrase (midPhrase, 1.79, 1.4, 200.0, -20.0f);

        const auto strict = run (midPhrase, 0.58f, true);
        const auto loose = run (midPhrase, 0.58f, false);

        std::fprintf (stderr, "        mid-phrase breath: %d with gaps only, %d without\n",
                      strict.breaths, loose.breaths);

        check (strict.breaths == 0, "between phrases rejects a breath with no gap before it");
        check (loose.breaths == 1, "between phrases off catches it");
    }

    // ---- the two monitor paths ---------------------------------------------
    {
        const auto processed = run (take, 0.58f, true, bl::MonitorMode::result);
        const auto removed = run (take, 0.58f, true, bl::MonitorMode::removed);
        const auto original = run (take, 0.58f, true, bl::MonitorMode::original);
        const auto bypassed = run (take, 0.58f, true, bl::MonitorMode::result, true);

        float worstSum = 0.0f;
        float worstOriginal = 0.0f;
        float worstBypass = 0.0f;
        size_t worstAt = 0;

        // Every monitor mode is fed by the same delay, so result + removed is
        // the input. The first 200 ms are skipped: the listen switch fades in
        // over 15 ms by design, which makes the two independent runs differ by
        // a fraction of a percent of that fade for a moment.
        for (size_t i = (size_t) processed.latency + (size_t) (0.2 * kSr); i < take.l.size(); ++i)
        {
            const float dry = take.l[i - (size_t) processed.latency];
            const float sumError = std::abs (processed.out[i] + removed.out[i] - dry);

            if (sumError > worstSum)
            {
                worstSum = sumError;
                worstAt = i;
            }

            worstOriginal = std::max (worstOriginal, std::abs (original.out[i] - dry));
            worstBypass = std::max (worstBypass, std::abs (bypassed.out[i] - dry));
        }

        std::fprintf (stderr, "        worst result+removed error %.3e at %.4f s\n",
                      worstSum, (double) worstAt / kSr - 0.120);

        check (worstSum < 1.0e-6f, "result plus removed is the input, sample for sample");
        check (worstOriginal < 1.0e-6f, "original plays the untouched, latency-matched input");
        check (worstBypass < 1.0e-6f, "bypass is the input exactly");
        check (processed.breaths > 0 && removed.breaths == processed.breaths,
               "the removed monitor is driven by the same detections");
    }

    // ---- bypass while listening to what was removed -------------------------
    {
        // Bypass means "the input", whatever the listen switch says. Listening
        // to the removed signal must not turn bypass into silence.
        const auto bypassedRemoved = run (take, 0.58f, true, bl::MonitorMode::removed, true);

        float worst = 0.0f;

        for (size_t i = (size_t) bypassedRemoved.latency + (size_t) (0.2 * kSr); i < take.l.size(); ++i)
            worst = std::max (worst, std::abs (bypassedRemoved.out[i] - take.l[i - (size_t) bypassedRemoved.latency]));

        std::fprintf (stderr, "        bypass with Removed selected, worst difference %.3e\n", worst);
        check (worst < 1.0e-6f, "bypass plays the input even when Removed is selected");
    }

    // ---- the voicing gate at every common sample rate ----------------------
    {
        // The voicing measurement is the hard gate that keeps sung notes safe.
        // It has to work at high sample rates too, not only at 44.1 / 48 kHz.
        bool allVoiced = true, allNoise = true;

        for (const double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        {
            bl::FrameAnalyser analyser;
            analyser.prepare (rate);

            std::vector<float> tone (16384, 0.0f), noise (16384, 0.0f);
            Rng rng;

            for (size_t i = 0; i < tone.size(); ++i)
            {
                const double ph = 2.0 * 3.14159265358979 * 196.0 * (double) i / rate;
                double s = 0.0;

                for (int h = 1; h <= 6; ++h)
                    s += std::sin (ph * h) / (double) h;

                tone[i] = (float) (0.2 * s);
                noise[i] = 0.2f * rng.next();
            }

            const auto voiced = analyser.analyse (tone.data(), (int) tone.size());
            const auto hiss = analyser.analyse (noise.data(), (int) noise.size());

            std::fprintf (stderr, "        %6.1f kHz: tone voicedness %.2f, noise %.2f\n",
                          rate / 1000.0, voiced.voicedness, hiss.voicedness);

            allVoiced = allVoiced && voiced.valid && voiced.voicedness > 0.8f;
            allNoise = allNoise && hiss.valid && hiss.voicedness < 0.5f;
        }

        check (allVoiced, "a sung note reads as voiced at 44.1 to 192 kHz");
        check (allNoise, "noise reads as unvoiced at 44.1 to 192 kHz");
    }

    // ---- no signal, no noise ------------------------------------------------
    {
        Signal silence (3.0);
        const auto result = run (silence, 1.0f);
        check (result.breaths == 0, "digital silence produces no breaths");
    }

    std::printf ("\n%s\n", failures == 0 ? "ALL CHECKS PASSED" : "CHECKS FAILED");
    return failures == 0 ? 0 : 1;
}
