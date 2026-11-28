#pragma once

#include "FrameAnalyser.h"
#include "DeEsser.h"

#include <atomic>
#include <cstdint>
#include <vector>

namespace bl
{

/** Display points kept for the editor. Power of two. */
constexpr int kDisplayCapacity = 8192;
constexpr int kDisplayMaskSize = kDisplayCapacity - 1;

/** Regions alive at once. At 120 ms of lookahead and the shortest breath this
    can never be more than a handful; the cap is only a guard. */
constexpr int kMaxRegions = 64;

/** Everything the detector and the gain stage need, already in the units the
    engine works in. The processor builds one of these from the parameters. */
struct BreathSettings
{
    bool inhaleEnabled = true;
    bool exhaleEnabled = false;
    float exhaleReductionDb = -9.0f;
    float reductionDb = -15.0f;
    float tolerance   = 0.58f;   // 0..1, higher finds more
    float smoothMs    = 30.0f;   // fade in/out
    bool  gapsOnly    = true;    // only breaths that follow a gap of silence
};

enum class MonitorMode { result = 0, removed = 1, original = 2 };

/** One point of the scrolling display: what the listener is hearing right now. */
struct DisplayPoint
{
    float level = 0.0f;    // 0..1 over -60..0 dBFS
    float gain  = 1.0f;    // 0..1, the gain applied to that audio
    bool  breath = false;
};

/**
    The whole signal path: detect inhalations, then ride their gain down with a
    fade, in one pass.

    The output is delayed by a fixed 120 ms. That delay is not for the fades: it
    is what lets a decision be final before any of the audio it applies to is
    heard. A region shorter than the minimum breath length is thrown away while
    every sample of it is still inside the delay, so a mis-detected consonant is
    never partly attenuated. It also means the fade can start exactly on the
    detected onset instead of wherever the detector happened to finish.
*/
class BreathEngine
{
public:
    BreathEngine();

    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    /** Adds the gain decision for this block. `monitor` picks what comes out:
        the processed voice, only what was taken away, or the dry delayed input. */
    void process (float* left, float* right, int numSamples,
                  const BreathSettings& settings, MonitorMode monitor, bool bypass);

    int latencySamples() const noexcept { return lookahead; }

    /** Display points per second (one per analysis hop). */
    float displayRate() const noexcept { return (float) (sr / (double) hop); }

    float deEssGain() const noexcept { return exhaleGain.load (std::memory_order_relaxed); }
    float inputLevel() const noexcept  { return inMeter.load (std::memory_order_relaxed); }
    float outputLevel() const noexcept { return outMeter.load (std::memory_order_relaxed); }
    int   breathCount() const noexcept { return breaths.load (std::memory_order_relaxed); }
    float removedSeconds() const noexcept { return removedTime.load (std::memory_order_relaxed); }

    /** The editor drains this at its own rate; overwriting old points is fine. */
    bool popDisplay (DisplayPoint& out);

private:
    struct Region
    {
        long long start = 0;
        long long end = 0;
        float depth = 1.0f;
        float scoreSum = 0.0f;
        int scoreHops = 0;
        int fade = 1;
        bool closed = false;
        bool accepted = false;
    };

    void processHop (const BreathSettings&);
    void openRegion (long long start, float score);
    void acceptRegion();
    void closeRegion (long long end);
    void pruneRegions (long long outputPos);
    void removeRegion (int index);
    float gainAt (long long pos) const;
    float scoreFor (float levelDb, const FrameFeatures&, float recentPeakDb) const;
    bool  voicedFor (const FrameFeatures&) const;
    void  pushDisplay (float levelDb, float gain);

    double sr = 48000.0;
    int hop = 128;
    int lookahead = 0;
    int lookaheadHops = 0;

    std::vector<float> delayL, delayR;
    int delayMask = 0;
    long long writePos = 0;

    DeEsser deEsser;
    float inhaleMix = 1.0f;
    std::atomic<float> exhaleGain { 1.0f };
    FrameAnalyser analyser;
    std::vector<float> hist;
    std::vector<float> hopBuf;
    int hopFill = 0;
    int hopsSinceFft = 0;
    FrameFeatures feat;

    std::vector<float> levelRing;
    int levelRingIndex = 0;

    float currentReductionDb = -15.0f;

    Region regions[kMaxRegions];
    int numRegions = 0;
    int openIndex = -1;

    std::vector<float> floorHistory;
    int floorWrite = 0;
    bool floorSeeded = false;
    float noiseFloorDb = -90.0f;
    float recentPeakDb = -90.0f;
    long long lastActivePos = 0;
    bool sawAudio = false;

    int fadeSamples = 1440;
    int minDurSamples = 3264;
    long long gapNeedSamples = 5760;
    float threshold = 0.546f;

    float monResult = 1.0f, monRemoved = 0.0f, monOriginal = 0.0f;
    float monCoef = 0.001f;

    std::atomic<float> inMeter { 0.0f }, outMeter { 0.0f };

    std::atomic<int> breaths { 0 };
    std::atomic<float> removedTime { 0.0f };

    DisplayPoint display[kDisplayCapacity];
    std::atomic<std::uint32_t> displayWrite { 0 }, displayRead { 0 };
};

} // namespace bl
