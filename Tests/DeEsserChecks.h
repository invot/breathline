#pragma once

#include "core/DeEsser.h"
#include <cstdio>

inline int runDeEsserChecks()
{
    int failures = 0;
    const auto check = [&] (bool ok, const char* name)
    {
        std::fprintf (stderr, "%s  %s\n", ok ? "[ok]  " : "[FAIL]", name);
        if (! ok) ++failures;
    };
    for (const double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        bl::DeEsser effect;
        effect.prepare (sr);
        double high = 0, low = 0, worstLink = 0;
        for (int i = 0; i < (int) sr; ++i)
        {
            const double t = i / sr;
            const double h = std::sin (2 * 3.141592653589793 * 9000 * t);
            const double l = std::sin (2 * 3.141592653589793 * 300 * t);
            float left = (float) (0.15 * h + 0.04 * l), right = -left;
            effect.process (left, right, true, -9.0f);
            worstLink = std::max (worstLink, (double) std::abs (left + right));
            if (i >= (int) (0.5 * sr)) { high += left * h; low += left * l; }
        }
        const double count = (int) sr - (int) (0.5 * sr);
        check (std::abs (2 * high / count) < 0.09, "sibilant band reduced at supported sample rates");
        check (std::abs (2 * low / count - 0.04) < 0.002, "low-frequency voice body preserved during de-essing");
        check (worstLink < 1.0e-7, "anti-phase stereo receives identical gain reduction");
        // Disabling a working stage must smoothly return to exact dry audio.
        bool finite = true;
        float difference = 0;
        for (int i = 0; i < (int) (2 * sr); ++i)
        {
            const float dry = 0.15f * (float) std::sin (2 * 3.141592653589793 * 9000 * i / sr);
            float left = dry, right = dry;
            effect.process (left, right, false, -9.0f);
            finite = finite && std::isfinite (left) && std::abs (left) < 1.0f;
            if (i > sr) difference = std::max (difference, std::abs (left - dry));
        }
        check (finite && difference == 0, "turning Exhale off settles to exact dry without instability");
        effect.reset();
        float worst = 0;
        for (int i = 0; i < (int) sr; ++i)
        {
            const float dry = 0.2f * (float) std::sin (2 * 3.141592653589793 * 500 * i / sr);
            float left = dry, right = dry;
            effect.process (left, right, true, -18.0f);
            worst = std::max (worst, std::abs (left - dry));
        }
        check (worst == 0, "low-frequency tones do not trigger Exhale");
        effect.reset();
        float left = 0, right = 0;
        effect.process (left, right, true, -18.0f);
        check (left == 0 && right == 0, "reset clears the de-esser tail");
    }
    return failures;
}
