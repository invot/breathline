#include "BreathEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace bl
{

namespace
{
    constexpr int kHop = 128;
    constexpr int kDisplayMask = kDisplayMaskSize;

    constexpr float kLookaheadSeconds = 0.120f;

    inline float smoothstep (float t)
    {
        t = std::clamp (t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    inline float ramp (float a, float b, float x)
    {
        if (b <= a)
            return x >= b ? 1.0f : 0.0f;

        return smoothstep ((x - a) / (b - a));
    }

    inline float dbToGain (float db)
    {
        return std::pow (10.0f, db * 0.05f);
    }

}

BreathEngine::BreathEngine() = default;

void BreathEngine::prepare (double newSampleRate, int maxBlockSize)
{
    sr = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    hop = kHop;

    lookahead = (int) std::ceil (kLookaheadSeconds * (float) sr / (float) hop) * hop;
    lookaheadHops = lookahead / hop;

    int size = 1;

    while (size < lookahead + maxBlockSize + 8)
        size <<= 1;

    delayMask = size - 1;
    delayL.assign ((size_t) size, 0.0f);
    delayR.assign ((size_t) size, 0.0f);

    analyser.prepare (sr);
    deEsser.prepare (sr);

    hist.assign ((size_t) analyser.frameSize(), 0.0f);
    hopBuf.assign ((size_t) hop, 0.0f);
    levelRing.assign ((size_t) lookaheadHops + 8, -90.0f);

    // 1.5 s of hop levels, used as a running minimum: whatever is continuously
    // there for that long is the track's noise bed, not a breath. It has to be
    // faster than a slow decay, or the first half minute of a hissy track would
    // hear the hiss as one endless inhale.
    const int floorHops = std::min (4096, std::max (16, (int) std::ceil (1.5 * sr / (double) hop)));
    floorHistory.assign ((size_t) floorHops, -90.0f);
    floorWrite = 0;

    monCoef = (float) (1.0 - std::exp (-1.0 / (0.015 * sr)));

    reset();
}

void BreathEngine::reset()
{
    std::fill (delayL.begin(), delayL.end(), 0.0f);
    std::fill (delayR.begin(), delayR.end(), 0.0f);

    deEsser.reset();
    inhaleMix = 1.0f;
    exhaleGain = 1.0f;
    writePos = 0;
    hopFill = 0;
    hopsSinceFft = 0;
    feat = {};
    numRegions = 0;
    openIndex = -1;
    noiseFloorDb = -90.0f;
    recentPeakDb = -90.0f;
    std::fill (floorHistory.begin(), floorHistory.end(), -90.0f);
    floorWrite = 0;
    lastActivePos = 0;
    sawAudio = false;
    monResult = 1.0f;
    monRemoved = 0.0f;
    monOriginal = 0.0f;
    inMeter = 0.0f;
    outMeter = 0.0f;
    breaths = 0;
    removedTime = 0.0f;
    std::fill (levelRing.begin(), levelRing.end(), -90.0f);
    levelRingIndex = 0;
    floorSeeded = false;
    displayWrite.store (0, std::memory_order_relaxed);
    displayRead.store (0, std::memory_order_relaxed);
}

float BreathEngine::scoreFor (float levelDb, const FrameFeatures& f, float peakDb) const
{
    if (! f.valid)
        return 0.0f;

    // High frequency presence, but capped: a pure "s" is almost all HF and
    // almost no body, and the cap keeps the hiss from carrying it on its own.
    const float sHf = ramp (0.09f, 0.28f, f.hfShare) * (1.0f - ramp (0.62f, 0.85f, f.hfShare));
    const float sMid = ramp (0.14f, 0.42f, f.midShare);
    const float sLow = 1.0f - ramp (0.24f, 0.55f, f.lowShare);
    const float sVoiced = 1.0f - ramp (0.22f, 0.55f, f.voicedness);
    const float sFlat = ramp (0.12f, 0.38f, f.flatness);
    const float sCentroid = 1.0f - ramp (3800.0f, 6500.0f, f.centroidHz);
    const float sLevel = std::clamp ((peakDb - levelDb - 2.0f) / 14.0f, 0.0f, 1.0f);

    return 0.14f * sHf
         + 0.24f * sMid
         + 0.12f * sLow
         + 0.20f * sVoiced
         + 0.12f * sFlat
         + 0.12f * sCentroid
         + 0.06f * sLevel;
}

bool BreathEngine::voicedFor (const FrameFeatures& f) const
{
    // Hard gate: a repeating waveform is a sung note or a voiced consonant,
    // and no breath will ever have one. This is what keeps a sustained vowel
    // safe even at the most permissive tolerance.
    return f.valid && f.voicedness > 0.62f;
}

void BreathEngine::process (float* left, float* right, int numSamples,
                            const BreathSettings& s, MonitorMode monitor, bool bypass)
{
    if (left == nullptr || right == nullptr || numSamples <= 0)
        return;

    const float t = std::clamp (s.tolerance, 0.0f, 1.0f);

    threshold      = 0.72f - 0.30f * t;                                      // 0.72 .. 0.42
    minDurSamples  = (int) std::lround ((100.0 - 55.0 * (double) t) * 0.001 * sr);  // 100 .. 45 ms
    gapNeedSamples = (long long) std::lround ((220.0 - 180.0 * (double) t) * 0.001 * sr); // 220 .. 40 ms

    fadeSamples = std::max (1, (int) std::lround (s.smoothMs * 0.001 * sr));
    currentReductionDb = std::min (0.0f, s.reductionDb);

    // Bypass always means the untouched input, whatever the listen switch says:
    // otherwise bypassing while listening to Removed would play silence. It
    // goes through the same 15 ms crossfade, so toggling it never clicks.
    const MonitorMode heard = bypass ? MonitorMode::original : monitor;

    const float resultTarget   = heard == MonitorMode::result ? 1.0f : 0.0f;
    const float removedTarget  = heard == MonitorMode::removed ? 1.0f : 0.0f;
    const float originalTarget = heard == MonitorMode::original ? 1.0f : 0.0f;

    float inPeak = 0.0f, outPeak = 0.0f;
    const int ringSize = (int) levelRing.size();

    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = left[i];
        const float inR = right[i];
        const long long p = writePos;

        delayL[(size_t) (p & delayMask)] = inL;
        delayR[(size_t) (p & delayMask)] = inR;

        hopBuf[(size_t) hopFill] = 0.5f * (inL + inR);

        ++writePos;

        if (++hopFill >= hop)
        {
            hopFill = 0;

            processHop (s);

            const long long outPos = writePos - lookahead;
            pruneRegions (outPos);

            // The level the listener is hearing now, i.e. what was measured one
            // delay ago.
            const float shownLevel = levelRing[(size_t) ((levelRingIndex - lookaheadHops + ringSize)
                                                          % ringSize)];

            pushDisplay (shownLevel, bypass ? 1.0f : 1.0f + inhaleMix * (gainAt (std::max (0LL, outPos)) - 1.0f));
        }

        const long long q = p - lookahead;

        float dryL = 0.0f, dryR = 0.0f;
        float g = 1.0f;

        if (q >= 0)
        {
            dryL = delayL[(size_t) (q & delayMask)];
            dryR = delayR[(size_t) (q & delayMask)];
            g = gainAt (q);
        }

        inhaleMix += ((s.inhaleEnabled ? 1.0f : 0.0f) - inhaleMix) * monCoef;
        g = 1.0f + inhaleMix * (g - 1.0f);
        float wetL = dryL * g, wetR = dryR * g;
        deEsser.process (wetL, wetR, s.exhaleEnabled, s.exhaleReductionDb);

        monResult   += (resultTarget   - monResult)   * monCoef;
        monRemoved  += (removedTarget  - monRemoved)  * monCoef;
        monOriginal += (originalTarget - monOriginal) * monCoef;

        const float weightSum = monResult + monRemoved + monOriginal;
        const float norm = weightSum > 1.0e-5f ? 1.0f / weightSum : 1.0f;

        left[i] = (wetL * monResult + (dryL - wetL) * monRemoved + dryL * monOriginal) * norm;
        right[i] = (wetR * monResult + (dryR - wetR) * monRemoved + dryR * monOriginal) * norm;

        inPeak = std::max (inPeak, std::max (std::abs (inL), std::abs (inR)));
        outPeak = std::max (outPeak, std::max (std::abs (left[i]), std::abs (right[i])));
    }

    exhaleGain.store (bypass ? 1.0f : deEsser.gain(), std::memory_order_relaxed);
    const float decay = (float) std::exp (-(double) numSamples / (0.25 * sr));

    inMeter.store (std::max (inPeak, inMeter.load (std::memory_order_relaxed) * decay),
                   std::memory_order_relaxed);
    outMeter.store (std::max (outPeak, outMeter.load (std::memory_order_relaxed) * decay),
                    std::memory_order_relaxed);
}

void BreathEngine::processHop (const BreathSettings& s)
{
    std::memmove (hist.data(), hist.data() + hop,
                  sizeof (float) * (size_t) ((int) hist.size() - hop));
    std::copy (hopBuf.begin(), hopBuf.end(), hist.end() - hop);

    double sum = 0.0;

    for (float v : hopBuf)
        sum += (double) v * (double) v;

    const float rms = (float) std::sqrt (sum / (double) hop);
    const float levelDb = 20.0f * std::log10 (rms + 1.0e-9f);

    if (++hopsSinceFft >= 2)
    {
        hopsSinceFft = 0;
        feat = analyser.analyse (hist.data(), (int) hist.size());
    }

    const long long hopEnd = writePos;
    const long long hopStart = hopEnd - hop;

    // Seed the whole window from the first hop, so a take that starts on a
    // hissy noise bed knows that bed is the floor from sample one instead of
    // waiting for the window to fill and hearing the first second as audio.
    if (! floorSeeded)
    {
        std::fill (floorHistory.begin(), floorHistory.end(), levelDb);
        floorSeeded = true;
    }

    floorHistory[(size_t) floorWrite] = levelDb;
    floorWrite = (floorWrite + 1) % (int) floorHistory.size();

    float lowest = floorHistory[0];

    for (float v : floorHistory)
        lowest = std::min (lowest, v);

    noiseFloorDb = std::max (-80.0f, lowest);

    const bool active = levelDb > noiseFloorDb + 8.0f && levelDb > -70.0f;

    // The gap is measured before this hop counts as audio, so the first active
    // hop of a breath still sees the silence that preceded it.
    const long long gap = hopStart - lastActivePos;
    const bool hadAudioBefore = sawAudio;

    if (active)
    {
        lastActivePos = hopEnd;
        sawAudio = true;
    }

    recentPeakDb = std::max (levelDb, recentPeakDb - 0.03f);

    const float score = scoreFor (levelDb, feat, recentPeakDb);

    const bool breathLike = s.inhaleEnabled && active
                            && feat.valid
                            && ! voicedFor (feat)
                            && score >= threshold
                            && feat.centroidHz <= 7200.0f
                            && feat.hfShare >= 0.08f
                            && feat.midShare >= 0.05f;

    if (breathLike)
    {
        if (openIndex >= 0)
        {
            auto& r = regions[openIndex];
            r.scoreSum += score;
            ++r.scoreHops;
        }
        else if (! s.gapsOnly || ! hadAudioBefore || gap >= gapNeedSamples)
        {
            openRegion (hopStart, score);
        }

        if (openIndex >= 0)
        {
            const auto& r = regions[openIndex];

            if (! r.accepted && hopEnd - r.start >= minDurSamples)
                acceptRegion();
        }
    }
    else if (openIndex >= 0)
    {
        closeRegion (hopEnd);
    }

    levelRingIndex = (levelRingIndex + 1) % (int) levelRing.size();
    levelRing[(size_t) levelRingIndex] = levelDb;
}

void BreathEngine::openRegion (long long start, float score)
{
    if (numRegions >= kMaxRegions)
    {
        for (int i = 0; i < numRegions; ++i)
        {
            if (regions[i].closed)
            {
                removeRegion (i);
                break;
            }
        }

        if (numRegions >= kMaxRegions)
            return;
    }

    Region& r = regions[numRegions];
    r = {};
    r.start = start;
    r.end = start + 1;
    r.scoreSum = score;
    r.scoreHops = 1;
    r.fade = fadeSamples;

    openIndex = numRegions;
    ++numRegions;
}

void BreathEngine::acceptRegion()
{
    if (openIndex < 0)
        return;

    auto& r = regions[openIndex];

    if (r.accepted)
        return;

    const float average = r.scoreSum / (float) r.scoreHops;
    const float span = std::max (0.06f, 0.92f - threshold);
    const float raw = std::clamp ((average - threshold) / span, 0.0f, 1.0f);
    const float confidence = 0.25f + 0.75f * raw;

    // A breath that only just cleared the threshold gets a shallower cut than
    // an obvious one, so a borderline call can never gut the track.
    const float depthDb = currentReductionDb * (0.45f + 0.55f * confidence);

    r.depth = dbToGain (depthDb);
    r.accepted = true;

    ++breaths;
}

void BreathEngine::closeRegion (long long end)
{
    if (openIndex < 0)
        return;

    auto& r = regions[openIndex];
    r.end = std::max (r.start + 1, end);

    // A region can reach the minimum length on a hop that itself scores below
    // the threshold. That last hop must not throw away a breath that did last
    // long enough, so the length test belongs here as well as in the open case.
    if (! r.accepted && r.end - r.start >= minDurSamples)
        acceptRegion();

    if (! r.accepted)
    {
        // Too short to be a breath. Every sample of it is still inside the
        // lookahead delay, so this costs nothing and no audio was affected.
        removeRegion (openIndex);
        return;
    }

    r.closed = true;

    removedTime.store (removedTime.load (std::memory_order_relaxed)
                           + (float) (r.end - r.start) / (float) sr,
                       std::memory_order_relaxed);

    openIndex = -1;
}

void BreathEngine::pruneRegions (long long outputPos)
{
    for (int i = 0; i < numRegions; )
    {
        if (regions[i].closed && regions[i].end < outputPos - 2)
            removeRegion (i);
        else
            ++i;
    }
}

void BreathEngine::removeRegion (int index)
{
    if (index < 0 || index >= numRegions)
        return;

    for (int i = index; i + 1 < numRegions; ++i)
        regions[i] = regions[i + 1];

    --numRegions;

    if (openIndex == index)
        openIndex = -1;
    else if (openIndex > index)
        --openIndex;
}

float BreathEngine::gainAt (long long pos) const
{
    float g = 1.0f;

    for (int i = 0; i < numRegions; ++i)
    {
        const auto& r = regions[i];

        if (! r.accepted || pos < r.start)
            continue;

        const long long end = r.closed ? r.end : pos + 1;

        if (pos >= end)
            continue;

        const long long fade = std::min ((long long) r.fade, (end - r.start) / 2);

        float value = r.depth;

        if (fade > 0 && pos - r.start < fade)
        {
            value = 1.0f + (r.depth - 1.0f)
                          * smoothstep ((float) (pos - r.start) / (float) fade);
        }
        else if (fade > 0 && r.closed && end - pos < fade)
        {
            // The fade back up finishes exactly where the breath does, so the
            // first sample of the next word already has full level.
            const float t = (float) (pos - (end - fade)) / (float) fade;
            value = r.depth + (1.0f - r.depth) * smoothstep (t);
        }

        g = std::min (g, value);
    }

    return g;
}

void BreathEngine::pushDisplay (float levelDb, float gain)
{
    DisplayPoint point;
    point.level = std::clamp ((levelDb + 60.0f) / 60.0f, 0.0f, 1.0f);
    point.gain = std::clamp (gain, 0.0f, 1.0f);
    point.breath = gain < 0.985f;

    const std::uint32_t write = displayWrite.load (std::memory_order_relaxed);
    display[write & kDisplayMask] = point;
    displayWrite.store (write + 1, std::memory_order_release);
}

bool BreathEngine::popDisplay (DisplayPoint& out)
{
    std::uint32_t read = displayRead.load (std::memory_order_relaxed);
    const std::uint32_t write = displayWrite.load (std::memory_order_acquire);

    if (read == write)
        return false;

    // While no editor is open nothing drains the ring, and the writer laps the
    // reader. Skip to the oldest point still held instead of replaying slots
    // that have been overwritten out of order.
    if (write - read > (std::uint32_t) kDisplayCapacity)
        read = write - (std::uint32_t) kDisplayCapacity;

    out = display[read & kDisplayMask];
    displayRead.store (read + 1, std::memory_order_release);
    return true;
}

} // namespace bl
