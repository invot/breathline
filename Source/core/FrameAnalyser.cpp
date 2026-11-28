#include "FrameAnalyser.h"

#include <algorithm>
#include <cmath>

namespace bl
{

namespace
{
    constexpr float kPi = 3.14159265358979323846f;

    int binFor (float hz, double sampleRate, int fftSize)
    {
        return std::max (0, (int) std::lround ((double) hz * (double) fftSize / sampleRate));
    }
}

void FrameAnalyser::prepare (double sampleRate)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;

    // Keep the window about 21 ms long at every rate: 1024 samples at 44.1 and
    // 48 kHz, 2048 at 88.2 and 96, 4096 at 176.4 and 192. A fixed 1024 would
    // shrink to 5 ms at 192 kHz, too short to hold even one period of a low
    // voice, and the voicing gate below would silently stop working.
    order = 10 + std::clamp ((int) std::lround (std::log2 (sr / 48000.0)), 0, 2);
    fftSize = 1 << order;
    fft.prepare (order);

    window.resize ((size_t) fftSize);
    frame.resize ((size_t) fftSize);

    for (int i = 0; i < fftSize; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * kPi * (float) i / (float) (fftSize - 1));

    // About 12 kHz for the pitch estimate: low enough to be cheap, high enough
    // that a 70 Hz voice still has ten samples per period.
    decimation = std::max (1, (int) std::lround (sr / 12000.0));
    decCount = fftSize / decimation;

    const double decimatedRate = sr / (double) decimation;
    minLag = std::max (2, (int) (decimatedRate / 1000.0));
    maxLag = std::min (decCount - 8, (int) (decimatedRate / 70.0));

    decimated.assign ((size_t) decCount, 0.0f);

    reset();
}

void FrameAnalyser::reset()
{
    work = {};
}

FrameFeatures FrameAnalyser::analyse (const float* samples, int numSamples)
{
    work = {};

    if (samples == nullptr || numSamples < fftSize)
        return work;

    const float* start = samples + (numSamples - fftSize);

    double energy = 0.0;

    for (int i = 0; i < fftSize; ++i)
    {
        const float s = start[i];
        energy += (double) s * s;
        frame[(size_t) i] = s * window[(size_t) i];
    }

    if (energy < 1.0e-12)
        return work;

    fft.forward (frame.data());

    const int lowBin  = std::max (1, binFor (60.0f, sr, fftSize));
    const int bodyBin = binFor (500.0f, sr, fftSize);    // low | body
    const int hissBin = binFor (2000.0f, sr, fftSize);   // body | hiss
    const int hissTop = binFor (9000.0f, sr, fftSize);
    const int highBin = std::min (fftSize / 2 - 1, binFor (12000.0f, sr, fftSize));

    double total = 0.0, low = 0.0, mid = 0.0, high = 0.0;
    double centroidNum = 0.0;

    for (int k = lowBin; k <= highBin; ++k)
    {
        const double p = (double) fft.power (k);
        const double hz = (double) k * sr / (double) fftSize;

        total += p;

        if (k < bodyBin)      low += p;
        else if (k < hissBin) mid += p;
        else if (k < hissTop) high += p;

        centroidNum += p * hz;
    }

    if (total < 1.0e-14)
        return work;

    work.lowShare = (float) (low / total);
    work.midShare = (float) (mid / total);
    work.hfShare  = (float) (high / total);
    work.centroidHz = (float) (centroidNum / total);

    // Spectral flatness: geometric over arithmetic mean. A tone's spectrum is
    // one tall bin and a floor, so its flatness is tiny; noise is near 1.
    {
        const int f0 = std::max (1, bodyBin);
        const int f1 = std::min (fftSize / 2 - 1, binFor (8000.0f, sr, fftSize));

        double logSum = 0.0, sum = 0.0;
        int count = 0;

        for (int k = f0; k <= f1; ++k)
        {
            const double p = (double) fft.power (k) + 1.0e-20;
            logSum += std::log (p);
            sum += p;
            ++count;
        }

        if (count > 2 && sum > 0.0)
            work.flatness = (float) std::clamp (std::exp (logSum / (double) count) / (sum / (double) count), 0.0, 1.0);
    }

    // Voicing: the best normalised autocorrelation over the 70-1000 Hz range.
    // A sung note repeats, a breath does not, and that is the one measurement
    // sibilance and breath do not share.
    {
        const float* src = start;

        for (int i = 0; i < decCount; ++i)
        {
            float sum = 0.0f;

            for (int j = 0; j < decimation; ++j)
                sum += src[i * decimation + j];

            decimated[(size_t) i] = sum / (float) decimation;
        }

        const int span = decCount - maxLag;
        float best = 0.0f;

        if (span > 16)
        {
            float e0 = 0.0f;

            for (int i = 0; i < span; ++i)
                e0 += decimated[(size_t) i] * decimated[(size_t) i];

            if (e0 > 1.0e-12f)
            {
                for (int lag = minLag; lag <= maxLag; ++lag)
                {
                    float num = 0.0f, e1 = 0.0f;

                    for (int i = 0; i < span; ++i)
                    {
                        const float a = decimated[(size_t) i];
                        const float b = decimated[(size_t) (i + lag)];
                        num += a * b;
                        e1 += b * b;
                    }

                    if (e1 > 1.0e-12f)
                    {
                        const float r = num / std::sqrt (e0 * e1);

                        if (r > best)
                            best = r;
                    }
                }
            }
        }

        work.voicedness = std::clamp (best, 0.0f, 1.0f);
    }

    work.valid = true;
    return work;
}

} // namespace bl
