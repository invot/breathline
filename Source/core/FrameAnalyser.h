#pragma once

#include "Fft.h"

#include <vector>

namespace bl
{

/** The spectral and periodicity measurements one analysis frame contributes.

    Everything here is a ratio, so the numbers do not move with the input level:
    a quiet breath and a loud one measure the same. */
struct FrameFeatures
{
    bool  valid = false;

    float lowShare = 0.0f;     // 60-500 Hz, the weight of a sung fundamental
    float midShare = 0.0f;     // 500-2000 Hz, the body a breath actually has
    float hfShare  = 0.0f;     // 2000-9000 Hz, the hiss
    float centroidHz = 0.0f;
    float flatness = 0.0f;     // 1 = noise, 0 = a tone. Over 500-8000 Hz.
    float voicedness = 0.0f;   // normalised autocorrelation peak, 0.05 breath .. 0.9 vowel
};

/** Turns a ~21 ms window into FrameFeatures. JUCE-free. */
class FrameAnalyser
{
public:
    void prepare (double sampleRate);
    void reset();

    FrameFeatures analyse (const float* samples, int numSamples);

    /** Samples per analysis window (about 21 ms, so it grows with the sample
        rate); the caller keeps at least this many. */
    int frameSize() const noexcept { return fftSize; }

private:
    double sr = 48000.0;
    Fft fft;
    int order = 10;
    int fftSize = 1024;

    std::vector<float> window;     // Hann
    std::vector<float> frame;
    std::vector<float> decimated;

    int decimation = 4;
    int decCount = 0;
    int minLag = 12;
    int maxLag = 171;

    FrameFeatures work;
};

} // namespace bl
